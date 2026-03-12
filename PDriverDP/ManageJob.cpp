#include "Core/PDriver.h"
#include "ManageJob.h"

#include "GlobalWS.h"
#include "JobWS.h"
#include "PDriverDP.h"
#include "Private.h"

#include "Core/Constants.h"
#include "Core/Error.h"
#include "Core/Intercept.h"
#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include "RLib/Error.h"
#include "RLib/Sprite.h"

#if Medusa
void sprite_clear32Ktable(JobWS& jobWS);
void sprite_free32Ktable(JobWS& jobWS);
#endif

static _kernel_oserror* managejob_heapFail(const CoreWS& ws)
{
    return LookupSingle(*(CoreWS *)&ws, ErrorBlock_HeapFail_Alloc);
}

static _kernel_oserror *set_printer_ignore(JobWS& jobWS)
{
    uint32_t r0 = 182;
    uint32_t r1 = 255;
    uint32_t r2 = 0;
    _kernel_oserror *err = XOS_Byte(&r0, &r1, &r2);
    if (!err) {
        jobWS.output().setSavedPrinterIgnore((uint8_t)r1);
    }
    return err;
}

static _kernel_oserror *restore_printer_ignore(const JobWS& jobWS)
{
    uint32_t r0 = 182;
    uint32_t r1 = jobWS.output().savedPrinterIgnore();
    uint32_t r2 = 0;
    return XOS_Byte(&r0, &r1, &r2);
}

static _kernel_oserror *losebuffersprite(JobWS& jobWS,
                                        CoreWS& ws,
                                        DpBufferSprite& buffer)
{
    AutoPassthrough autoPT(ws, Passthrough_Sprite);

    if (!buffer.hasName())
        return nullptr;

    Sprite::Selector selector(myspriteop(&jobWS, buffer));
    _kernel_oserror* err = Sprite::xdeleteSprite(selector);
    buffer.reset();
    return err;
}

static _kernel_oserror *managejob_abortalt(JobWS& jobWS,
                                          CoreWS& ws,
                                          uint32_t fatalityFlags)
{
    _kernel_oserror *firstErr = restore_printer_ignore(jobWS);
    _kernel_oserror *err = restore_output_state(&jobWS, ws);
    if (!firstErr && err) {
        firstErr = err;
    }

#if Medusa
    sprite_free32Ktable(jobWS);
#endif

#if Libra1
    /* Attempt to shrink the RMA for old strip types. */
    {
        int32_t change = -1000 * 1024;
        (void)XOS_ChangeDynamicArea(1, change);
    }
#endif

    PDumperCall call = {0};
    call.r0 = (uint32_t)(uintptr_t)&jobWS.config().pdumperWord();
    call.r1 = jobWS.jobhandle;
    call.r2 = jobWS.config().stripType();
    call.r3 = fatalityFlags;
#if Libra1
    if (fatalityFlags & (1u << 24)) {
        call.r4 = (uint32_t)(uintptr_t)jobWS.config().configBytes();
    }
#endif
    err = CallPDumperForJob(&jobWS, ws, PDumperReason_AbortJob, &call);
    if (!firstErr && err) {
        firstErr = err;
    }

#if Libra1
    {
        uint32_t fatality = fatalityFlags & ~(1u << 24);
        if (fatality == 2u) {
            (void)XOS_Args(3, (int32_t)jobWS.jobhandle, 0);
        }
    }
#endif

    /* Delete buffer sprites. */
    {
        uint32_t passes = jobWS.config().noPasses();
        if (passes == 0u)
            passes = 1u;
        if (jobWS.config().stripType() == 3)
            passes += 1;

        for (uint32_t index = 1; index <= passes; ++index) {
            (void)losebuffersprite(jobWS, ws, jobWS.output().lineBuffer(index));
        }
    }
    jobWS.output().lineBuffer(0).reset();

    (void)losebuffersprite(jobWS, ws, jobWS.output().rotationBuffer());

    if (jobWS.output().vduSaveArea() != nullptr) {
        (void)rma_free(jobWS.output().vduSaveArea());
        jobWS.output().vduSaveArea() = nullptr;
    }

    if (jobWS.output().ownsSpriteAreaAllocation()) {
        (void)rma_free((const void *)(uintptr_t)jobWS.output().spriteArea());
        jobWS.output().spriteAreaRef() = nullptr;
    }

    if (jobWS.output().sAreaChange() != 0) {
        int32_t change = -(int32_t)jobWS.output().sAreaChange();
        (void)XOS_ChangeDynamicArea(3, change);
        jobWS.output().sAreaChange() = 0;
    }

    jobWS.output().markSpriteAreaUnavailable();
    (void)XColourTrans_InvalidateCache();

    return firstErr;
}

_kernel_oserror *managejob_allocate(const CoreWS& ws,
                                   CoreJobWS*& jobWS)
{
    PDriverWS *dpWS = (PDriverWS *)&ws;

    if (dpWS->printer_pdumper_pointer == 0) {
        const char *cmd = (const char *)(uintptr_t)dpWS->pending_pdumper_command;
        if (cmd && cmd[0] != '\0') {
            _kernel_oserror *cliErr = XOS_CLI(cmd);
            if (cliErr) {
                return cliErr;
            }
        }
        if (dpWS->printer_pdumper_pointer == 0) {
            return LookupSingle(*(CoreWS *)&ws,
                                ErrorBlock_PDumperUndeclared);
        }
    }

    JobWS *dpJobWS = new JobWS;
    if (dpJobWS == nullptr)
        return managejob_heapFail(ws);

    dpJobWS->config().copyFrom(*dpWS);
    jobWS = dpJobWS;

#if Medusa
    sprite_clear32Ktable(*dpJobWS);
#endif

    return nullptr;
}

_kernel_oserror* managejob_destroy(CoreJobWS* coreJobWS)
{
    if (coreJobWS == nullptr)
        return nullptr;

    delete &toJobWS(*coreJobWS);
    return nullptr;
}

_kernel_oserror *managejob_init(const char *title,
                               CoreJobWS& coreJobWS,
                               CoreWS& ws)
{
    (void)title;
    JobWS& jobWS(toJobWS(coreJobWS));

    jobWS.output().vduSaveArea() = nullptr;
    jobWS.output().savedVduState().unset(); // no redirection yet
    jobWS.output().currentRectRef() = nullptr;
    jobWS.output().currentBuffer() = nullptr;
    for (uint32_t i = 0; i < max_passes + 2; ++i)
        jobWS.output().lineBuffer(i).reset();
    jobWS.output().rotationBuffer().reset();
    jobWS.output().setDumpPassImageCount(0);
    for (uint32_t i = 0; i < max_passes + 1; ++i)
        jobWS.output().dumpPassImages()[i] = nullptr;
    jobWS.output().setBufferMarked(false);
    jobWS.plot().clearDashStyle();
    jobWS.output().sAreaChange() = 0;
    jobWS.config().setPass(0);

    (void)font_fontslost(ws);

    jobWS.output().markSpriteAreaUnavailable();

    int32_t halftone = Divide((int32_t)coreJobWS.info.pixelResX,
                              (int32_t)coreJobWS.info.htoneResX);
    if (halftone >= 256) {
        return LookupSingle(ws, ErrorBlock_PrintBadHalftone);
    }
    jobWS.output().setHalftoneX((uint8_t)halftone);

    halftone = Divide((int32_t)coreJobWS.info.pixelResY,
                      (int32_t)coreJobWS.info.htoneResY);
    if (halftone >= 256) {
        return LookupSingle(ws, ErrorBlock_PrintBadHalftone);
    }
    jobWS.output().setHalftoneY((uint8_t)halftone);

    PDumperCall call = {0};
    call.r0 = (uint32_t)(uintptr_t)&jobWS.config().pdumperWord();
    call.r1 = (uint32_t)coreJobWS.jobhandle;
    call.r2 = jobWS.config().stripType();

    return CallPDumperForJob(&jobWS, ws, PDumperReason_StartJob, &call);
}

_kernel_oserror *managejob_finalise(CoreJobWS *coreJobWS,
                                   CoreWS& ws)
{
    if (coreJobWS == nullptr) {
        return nullptr;
    }
    return managejob_abortalt(toJobWS(*coreJobWS), ws, 1);
}

_kernel_oserror *managejob_suspend(CoreJobWS *coreJobWS,
                                  CoreWS& ws)
{
    if (coreJobWS == nullptr) {
        return nullptr;
    }
    JobWS& jobWS(toJobWS(*coreJobWS));

    _kernel_oserror *err = restore_printer_ignore(jobWS);
    if (err) {
        (void)makepersistenterror(ws, err);
        return err;
    }

    err = restore_output_state(&jobWS, ws);
    if (err) {
        (void)makepersistenterror(ws, err);
        return err;
    }

    jobWS.output().savedVduState().unset();

    return nullptr;
}

void managejob_resume(CoreJobWS *coreJobWS,
                      CoreWS& ws)
{
    if (coreJobWS == nullptr) {
        return;
    }
    JobWS& jobWS(toJobWS(*coreJobWS));

    if (jobWS.output().hasSpriteAreaSelection()) {
        _kernel_oserror *err = redirect_output(&jobWS, ws);
        if (err) {
            (void)makepersistenterror(ws, err);
            return;
        }
    }

    _kernel_oserror *err = set_printer_ignore(jobWS);
    if (err) {
        (void)makepersistenterror(ws, err);
    }
}

_kernel_oserror *managejob_abort(CoreJobWS *coreJobWS,
                                CoreWS& ws)
{
    if (coreJobWS == nullptr) {
        return nullptr;
    }

    uint32_t fatality = 2;
#if Libra1
    fatality |= (1u << 24);
#endif
    return managejob_abortalt(toJobWS(*coreJobWS), ws, fatality);
}
