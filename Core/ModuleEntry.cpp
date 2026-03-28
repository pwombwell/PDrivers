#include "cmhg.h"

#include "PDriver.h"

#include "Constants.h"
#include "Device.h"
#include "Intercept.h"
#include "Job.h"
#include "MsgCode.h"
#include "Workspace.h"

#include "RLib/OS/Sprite.h"

#include "swis.h"

extern "C" void pdriver_entry(void);

static void initModuleState(CoreWS& ws)
{
    ws.modulePrivateWord = nullptr;
    ws.currenthandle = 0;
    ws.currentws = 0;
    ws.printjoblist = 0;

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

static MyError allocateModuleWorkspace(void* pw)
{
    CoreWS* ws = nullptr;
    MyError err = allocatePDriverWS(ws);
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

static MyError declareDriver(void* pw)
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
    MyError err;

    (void)tail;
    (void)podule_base;

    err = allocateModuleWorkspace(pw);
    if (err != nullptr)
        return err.toKernelOSError();

    err = configure_init(coreWs(pw));
    if (err != nullptr) {
        freeModuleWorkspace(pw);
        return err.toKernelOSError();
    }

    err = declareDriver(pw);
    if (err != nullptr) {
        configure_finalise(coreWs(pw));
        freeModuleWorkspace(pw);
        return err.toKernelOSError();
    }

    // Intercept SpriteV so that we can maintain information about where output
    // is redirected. Note that this is completely independent of the interception
    // done during a print job.
    err = claimMonitorOutput(coreWs(pw));
    if (err != nullptr) {
        (void)_swix(XPDriver_RemoveDriver, _IN(0), PrinterNumber);
        configure_finalise(coreWs(pw));
        freeModuleWorkspace(pw);
        return err.toKernelOSError();
    }

    return nullptr;
}

_kernel_oserror* Module_Finalisation(int fatal, int podule_base, void* pw)
{
    CoreWS* ws = coreWsSlot(pw);

    (void)fatal;
    (void)podule_base;

    if (ws == nullptr)
        return nullptr;

    if (ws->printjoblist != nullptr)
        return ws->messages.lookupSingle(ErrorBlock_PrintInUse).toKernelOSError();

    (void)_swix(XPDriver_RemoveDriver, _IN(0), PrinterNumber);
    configure_finalise(*ws);
    ws->messages.close();

    if (ws->globalInfo.printerName != 0) {
        (void)rma_free(ws->globalInfo.printerName);
        ws->globalInfo.printerName = 0;
        ws->globalInfo.nameLength = 0;
    }

    (void)ws->fontlist.empty();
    (void)releaseMonitorOutput(*ws);
    freeModuleWorkspace(pw);

    return nullptr;
}

void Module_Service(int service, _kernel_swi_regs* r, void* pw)
{
    CoreWS* ws = coreWsSlot(pw);
    if (ws == nullptr)
        return;

    MyError err;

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
        ws->spriteparams.setToScreen();
        (void)adjustintercept(*ws);
        break;

    case Service_WimpReportError:
        ws->m_interception.setWimpReportError(bool(r->r[0]));

        if (ws->currenthandle != 0) {
            if (r->r[0] != 0)
                err = managejob_suspend(ws->currentws, *ws);
            else
                err = managejob_resume(ws->currentws, *ws);
        }

        (void) ws.m_interception.adjust(err, *ws);
        break;

    case Service_PDriverGetMessages:
        ws->messages.serviceMessages(r);
        break;
    }
}
