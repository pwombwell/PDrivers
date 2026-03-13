#include "cmhg.h"

#include "PDriver.h"

#include "Device.h"
#include "Intercept.h"
#include "Job.h"
#include "MsgCode.h"
#include "Workspace.h"

#include "RLib/Sprite.h"

#include "swis.h"

extern "C" void pdriver_entry(void);

static const uint32_t Service_ModeChange = 0x46u;
static const uint32_t Service_WimpReportError = 0x57u;
static const uint32_t Service_PDriverStarting = 0x65u;
static const uint32_t Service_PDriverGetMessages = 0x78u;
static const uint32_t Service_Reset = 0x27u;
static const uint32_t XPDriver_DeclareDriver = 0xA0156u;
static const uint32_t XPDriver_RemoveDriver = 0xA0157u;

static void setScreenParams(uint32_t* rawParams)
{
    rawParams[0] = Sprite::AreaValue_UserPtr + 0x3Cu;
    rawParams[1] = 0;
    rawParams[2] = 0;
    rawParams[3] = 1;
}

static void initModuleState(CoreWS& ws)
{
    ws.modulePrivateWord = nullptr;
    ws.currenthandle = 0;
    ws.currentws = 0;
    ws.printjoblist = 0;

    ws.sharedMessages = 0;
    initintercept(ws);

    ws.globalInfo.nameLength = 0;
    ws.globalInfo.printerName = 0;
    ws.globalInfo.printer = 0;

    ws.fontlist.init();

    ws.ctrans_selgentab_R5 = 0;
    ws.jpeg_ctransflag = false;
    ws.jpeg_maxmemory = 0;
    ws.counting_pass = 0;
    ws.counting_nextrect = 0;
    ws.temprmablock = 0;

    ws.vdupassdownparams[0] = 0;
    ws.vdupassdownparams[1] = 0;
    ws.vdupassdownparams[2] = 0;

    ws.escapedepth = 0;
    ws.oldescapestate = 0;
    ws.oldescapeeffect = 0;
}

static void releaseTempRmaBlock(CoreWS& ws)
{
    if (ws.temprmablock == nullptr)
        return;

    void* block = ws.temprmablock;
    ws.temprmablock = nullptr;
    (void)rma_free(block);
}

static void notifyFontsLost(CoreWS& ws)
{
    FileHandle savedHandle = ws.currenthandle;
    CoreJobWS* savedWs = ws.currentws;

    for (CoreJobWS* jobWS = ws.printjoblist; jobWS != nullptr; jobWS = jobWS->joblink) {
        ws.currenthandle = jobWS->jobhandle;
        ws.currentws = jobWS;
        font_fontslost(ws);
    }

    ws.currenthandle = savedHandle;
    ws.currentws = savedWs;
}

static _kernel_oserror* allocateModuleWorkspace(void* pw)
{
    CoreWS* ws = nullptr;
    _kernel_oserror* err = allocatePDriverWS(ws);
    if (err != nullptr)
        return err;

    coreWsSlot(pw) = ws;
    initModuleState(*ws);
    ws->modulePrivateWord = pw;
    return nullptr;
}

static void freeModuleWorkspace(void* pw)
{
    freePDriverWS(coreWsSlot(pw));
    coreWsSlot(pw) = nullptr;
}

static _kernel_oserror* declareDriver(void* pw)
{
    return _swix(XPDriver_DeclareDriver,
                 _INR(0,2),
                 (void*)&pdriver_entry,
                 pw,
                 PrinterNumber);
}

_kernel_oserror* Module_Initialisation(const char* tail,
                                       int podule_base,
                                       void* pw)
{
    _kernel_oserror* err;

    (void)tail;
    (void)podule_base;

    err = allocateModuleWorkspace(pw);
    if (err != nullptr)
        return err;

    err = configure_init(coreWs(pw));
    if (err != 0) {
        freeModuleWorkspace(pw);
        return err;
    }

    err = declareDriver(pw);
    if (err != 0) {
        configure_finalise(coreWs(pw));
        freeModuleWorkspace(pw);
        return err;
    }

    err = claimMonitorOutput(coreWs(pw));
    if (err != 0) {
        (void)_swix(XPDriver_RemoveDriver, _IN(0), PrinterNumber);
        configure_finalise(coreWs(pw));
        freeModuleWorkspace(pw);
        return err;
    }

    return 0;
}

_kernel_oserror* Module_Finalisation(int fatal, int podule_base, void* pw)
{
    CoreWS* ws = coreWsSlot(pw);

    (void)fatal;
    (void)podule_base;

    if (ws == nullptr)
        return nullptr;

    if (ws->printjoblist != 0) {
        return LookupSingle(*ws, ErrorBlock_PrintInUse);
    }

    (void)_swix(XPDriver_RemoveDriver, _IN(0), PrinterNumber);
    configure_finalise(*ws);
    CloseMessages(*ws);

    if (ws->globalInfo.printerName != 0) {
        (void)rma_free(ws->globalInfo.printerName);
        ws->globalInfo.printerName = 0;
        ws->globalInfo.nameLength = 0;
    }

    (void)ws->fontlist.empty();
    (void)releaseMonitorOutput(*ws);
    freeModuleWorkspace(pw);
    return 0;
}

void Module_Service(int service, _kernel_swi_regs* r, void* pw)
{
    CoreWS* ws = coreWsSlot(pw);
    if (ws == nullptr)
        return;

    switch ((uint32_t)service) {
    case Service_Reset:
        initintercept(*ws);
        (void)claimMonitorOutput(*ws);
        notifyFontsLost(*ws);
        releaseTempRmaBlock(*ws);
        (void)PDriver_Reset_Handler(0, nullptr, pw);
        break;

    case Service_PDriverStarting:
        (void)declareDriver(pw);
        break;

    case Service_ModeChange:
        setScreenParams(ws->spriteparams);
        (void)adjustintercept(*ws);
        break;

    case Service_WimpReportError:
        ws->wimpreportflag = (uint8_t)r->r[0];
        if (ws->currenthandle != 0u && ws->currentws != 0) {
            if (r->r[0] == 0u) {
                managejob_resume(ws->currentws, *ws);
            } else {
                (void)managejob_suspend(ws->currentws, *ws);
            }
        }
        (void)adjustintercept(*ws);
        break;

    case Service_PDriverGetMessages:
        ServiceMessages(*ws, (uint32_t*)&r->r[1], (uint32_t*)&r->r[3]);
        break;
    }
}
