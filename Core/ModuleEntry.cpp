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
extern "C" void __cpp_initialise(void);
extern "C" void __cpp_finalise(void);

static void notifyFontsLost(CoreWS& ws)
{
    JobManager& jobMgr(ws.jobMgr());

    CoreJobWS* initialJob = jobMgr.current();

    for (CoreJobWS* jobWS = ws.jobMgr().list(); jobWS != nullptr; jobWS = jobWS->joblink) {
        jobMgr.temporarilySetJob(jobWS);

        font_fontslost(ws);
    }

    jobMgr.temporarilySetJob(initialJob);
}

static MyError declareDriver(void* pw)
{
    return _swix(PDriver_DeclareDriver, _INR(0,2),
                 &pdriver_entry, pw, PrinterNumber);
}

_kernel_oserror* Module_Initialisation(const char* tail,
                                       int podule_base,
                                       void* pw)
{
    MyError err;

    __cpp_initialise();

    // Currently it's a static global. There's no particular difference
    // between allocating statically or at runtime - both are RMA-allocated
    // blocks.
    // However, it sort of feels cleaner to have a single Module class that
    // owns objects rather than have global objects scattered amongst source
    // files, as you'd tend to do with a module written in C.
    CoreWS& ws(CoreWS::instance());

    ws.modulePrivateWord = pw;

    // Device.h call.
    err = configure_init(ws);
    if (err != nullptr) {
        __cpp_finalise();
        return err.toKernelOSError();
    }

    err = declareDriver(pw);
    if (err != nullptr) {
        configure_finalise(ws);
        __cpp_finalise();
        return err.toKernelOSError();
    }

    // Intercept SpriteV so that we can maintain information about where output
    // is redirected. Note that this is completely independent of the interception
    // done during a print job.
    err = claimMonitorOutput(ws);
    if (err != nullptr) {
        (void)_swix(XPDriver_RemoveDriver, _IN(0), PrinterNumber);
        configure_finalise(ws);
        __cpp_finalise();
        return err.toKernelOSError();
    }

    return nullptr;
}

_kernel_oserror* Module_Finalisation(int fatal, int podule_base, void* pw)
{
    CoreWS& ws(CoreWS::instance());

    if (ws.jobMgr().list() != nullptr)
        return ws.messages.lookupError(ErrorBlock_PrintInUse).toKernelOSError();

    (void)_swix(XPDriver_RemoveDriver, _IN(0), PrinterNumber);
    configure_finalise(ws);
    ws.messages.close();

    (void)ws.fontlist.empty();
    (void)releaseMonitorOutput(ws);

    __cpp_finalise();

    return nullptr;
}

void Module_Service(int service, _kernel_swi_regs* r, void* pw)
{
    MyError err;
    CoreWS& ws = CoreWS::instance();

    switch ((uint32_t)service) {
    case Service_Reset:
        ws.m_interceptMgr.init();
        (void)claimMonitorOutput(ws);
        notifyFontsLost(ws);
        (void)PDriver_Reset_Handler(0, nullptr, pw);
        break;

    case Service_PDriverStarting:
        (void)declareDriver(pw);
        break;

    case Service_ModeChange:
        ws.spriteparams.setToScreen();
        (void)adjustintercept(ws);
        break;

    case Service_WimpReportError:
        ws.m_interceptMgr.setWimpReportError(bool(r->r[0]));

        if (ws.currentJob() != nullptr) {
            if (r->r[0] != 0)
                err = managejob_suspend(ws.currentJob(), ws);
            else
                err = managejob_resume(ws.currentJob(), ws);
        }

        (void)ws.m_interceptMgr.adjust(err);
        break;

    case Service_PDriverGetMessages:
        ws.messages.serviceMessages(r);
        break;
    }
}
