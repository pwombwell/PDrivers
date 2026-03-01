#include "PDriverDP/ManageJob.h"

#include <stddef.h>
#include <string.h>

#include "Core/Constants.h"
#include "Core/Error.h"
#include "Core/MsgCode.h"
#include "Core/Sprite.h"
#include "Core/OS.h"
#include "PDriverDP/GlobalWS.h"
#include "PDriverDP/JobWS.h"
#include "PDriverDP/PDriverDP.h"
#include "PDriverDP/Private.h"

/* Error blocks from assembler. */
extern const _kernel_oserror ErrorBlock_PDumperUndeclared;
extern const _kernel_oserror ErrorBlock_PrintBadHalftone;

extern const uint32_t ModHandReason_Claim;
extern const uint32_t ModHandReason_Free;

#if Medusa
void sprite_clear32Ktable(void);
void sprite_free32Ktable(void);
#endif

static _kernel_oserror *set_printer_ignore(PDriverDPJobWorkspace *job_ws) {
    uint32_t r0 = 182;
    uint32_t r1 = 255;
    uint32_t r2 = 0;
    _kernel_oserror *err = XOS_Byte(&r0, &r1, &r2);
    if (!err) {
        job_ws->job_saved_pignore = (uint8_t)r1;
    }
    return err;
}

static _kernel_oserror *restore_printer_ignore(PDriverDPJobWorkspace *job_ws) {
    uint32_t r0 = 182;
    uint32_t r1 = job_ws->job_saved_pignore;
    uint32_t r2 = 0;
    return XOS_Byte(&r0, &r1, &r2);
}

static _kernel_oserror *losebuffersprite(PDriverDPJobWorkspace *job_ws,
                                        CoreGlobalWorkspace *core_ws,
                                        uint8_t *name) {
    uint32_t r0 = SpriteReason_DeleteSprite;
    uint32_t r1 = 0;
    uint32_t r2 = (uint32_t)(uintptr_t)name;
    uint32_t r3 = 0, r4 = 0, r5 = 0, r6 = 0, r7 = 0;
    return myspriteop(job_ws, core_ws, &r0, &r1, &r2, &r3, &r4, &r5, &r6, &r7);
}

static _kernel_oserror *managejob_abortalt(PDriverDPJobWorkspace *job_ws,
                                          CoreGlobalWorkspace *core_ws,
                                          uint32_t fatality_flags) {
    _kernel_oserror *first_err = restore_printer_ignore(job_ws);
    _kernel_oserror *err = restore_output_state(job_ws, core_ws);
    if (!first_err && err) {
        first_err = err;
    }

#if Medusa
    sprite_free32Ktable();
#endif

#if Libra1
    /* Attempt to shrink the RMA for old strip types. */
    {
        int32_t change = -1000 * 1024;
        (void)XOS_ChangeDynamicArea(1, change);
    }
#endif

    PDumperCall call = {0};
    call.r0 = (uint32_t)(uintptr_t)&job_ws->job_pdumper_word;
    call.r1 = job_ws->core.jobhandle;
    call.r2 = job_ws->job_strip_type;
    call.r3 = fatality_flags;
#if Libra1
    if (fatality_flags & (1u << 24)) {
        call.r4 = (uint32_t)(uintptr_t)&job_ws->job_dump_depth;
    }
#endif
    err = CallPDumperForJob(job_ws, core_ws, PDumperReason_AbortJob, &call);
    if (!first_err && err) {
        first_err = err;
    }

#if Libra1
    {
        uint32_t fatality = fatality_flags & ~(1u << 24);
        if (fatality == 2u) {
            (void)XOS_Args(3, (int32_t)job_ws->core.jobhandle, 0);
        }
    }
#endif

    /* Delete buffer sprites. */
#if MultiplePasses
    {
        uint32_t passes = job_ws->job_no_passes;
        if (job_ws->job_strip_type == 3) {
            passes += 1u;
        }
        uint8_t *entry = job_ws->job_linebuffer + 12;
        while (passes > 0) {
            (void)losebuffersprite(job_ws, core_ws, entry);
            entry += 12;
            passes--;
        }
    }
#else
    (void)losebuffersprite(job_ws, core_ws, job_ws->job_linebuffer);
#endif

    (void)losebuffersprite(job_ws, core_ws, job_ws->job_rotationbuffer);

    if (job_ws->job_VDUsavearea != 0) {
        void *block = (void *)(uintptr_t)job_ws->job_VDUsavearea;
        (void)XOS_Module(ModHandReason_Free, block, 0, NULL);
        job_ws->job_VDUsavearea = 0;
    }

    if ((int32_t)job_ws->job_spritearea > 0) {
        void *block = (void *)(uintptr_t)job_ws->job_spritearea;
        (void)XOS_Module(ModHandReason_Free, block, 0, NULL);
        job_ws->job_spritearea = 0;
    }

    if (job_ws->job_sarea_change != 0) {
        int32_t change = -(int32_t)job_ws->job_sarea_change;
        (void)XOS_ChangeDynamicArea(3, change);
        job_ws->job_sarea_change = 0;
    }

    job_ws->job_spritearea = (uint32_t)-1;
    (void)XColourTrans_InvalidateCache();

    return first_err;
}

_kernel_oserror *managejob_allocate(const CoreGlobalWorkspace *core_ws,
                                   int32_t handle,
                                   CoreJobWorkspace **job_ws_out) {
    if (!core_ws) {
        return NULL;
    }

    PDriverDPGlobalWorkspace *dp_ws = (PDriverDPGlobalWorkspace *)core_ws;

    if (dp_ws->printer_pdumper_pointer == 0) {
        const char *cmd = (const char *)(uintptr_t)dp_ws->pending_pdumper_command;
        if (cmd && cmd[0] != '\0') {
            _kernel_oserror *cli_err = XOS_CLI(cmd);
            if (cli_err) {
                return cli_err;
            }
        }
        if (dp_ws->printer_pdumper_pointer == 0) {
            return LookupSingle((CoreGlobalWorkspace *)core_ws,
                                &ErrorBlock_PDumperUndeclared);
        }
    }

    void *block = NULL;
    _kernel_oserror *err = XOS_Module(ModHandReason_Claim, NULL,
                                     (uint32_t)sizeof(PDriverDPJobWorkspace),
                                     &block);
    if (err) {
        return err;
    }

    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)block;
    if (job_ws_out) {
        *job_ws_out = &job_ws->core;
    }

    size_t config_len = offsetof(PDriverDPJobWorkspace, job_leftmargin) -
                        offsetof(PDriverDPJobWorkspace, job_dump_depth);
    memcpy(&job_ws->job_dump_depth, &dp_ws->printer_dump_depth, config_len);

    job_ws->job_pdumper_word = 0;

    PDumperCall call = {0};
    call.r0 = (uint32_t)(uintptr_t)&job_ws->job_pdumper_word;
    call.r1 = (uint32_t)handle;
    call.r2 = job_ws->job_strip_type;
    err = CallPDumperForJob(job_ws, (CoreGlobalWorkspace *)core_ws, PDumperReason_StartJob, &call);
    if (err) {
        return err;
    }

#if Medusa
    sprite_clear32Ktable();
#endif

    return NULL;
}

_kernel_oserror *managejob_init(int32_t handle,
                               const char *title,
                               CoreJobWorkspace *job_ws_base,
                               CoreGlobalWorkspace *core_ws) {
    (void)title;
    (void)handle;
    if (!job_ws_base || !core_ws) {
        return NULL;
    }

    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)job_ws_base;

    job_ws->job_VDUsavearea = 0;
    job_ws->job_savedVDUstate[0] = 0;
    job_ws->job_currentrect = 0;
    job_ws->job_dashstyle = 0;
    job_ws->job_sarea_change = 0;
    job_ws->job_htonealign = 0;

    (void)font_fontslost(core_ws);

    job_ws->job_spritearea = (uint32_t)-1;

    int32_t halftone = Divide((int32_t)job_ws_base->info.pixelResX,
                              (int32_t)job_ws_base->info.htoneResX);
    if (halftone >= 256) {
        return LookupSingle(core_ws, &ErrorBlock_PrintBadHalftone);
    }
    job_ws->job_halftoneX = (uint8_t)halftone;

    halftone = Divide((int32_t)job_ws_base->info.pixelResY,
                      (int32_t)job_ws_base->info.htoneResY);
    if (halftone >= 256) {
        return LookupSingle(core_ws, &ErrorBlock_PrintBadHalftone);
    }
    job_ws->job_halftoneY = (uint8_t)halftone;

    return NULL;
}

_kernel_oserror *managejob_finalise(int32_t handle,
                                   CoreJobWorkspace *job_ws_base,
                                   CoreGlobalWorkspace *core_ws) {
    (void)handle;
    if (!job_ws_base || !core_ws) {
        return NULL;
    }
    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)job_ws_base;
    return managejob_abortalt(job_ws, core_ws, 1);
}

_kernel_oserror *managejob_suspend(CoreJobWorkspace *job_ws_base,
                                  CoreGlobalWorkspace *core_ws) {
    if (!job_ws_base || !core_ws) {
        return NULL;
    }
    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)job_ws_base;

    _kernel_oserror *err = restore_printer_ignore(job_ws);
    if (err) {
        (void)makepersistenterror(core_ws, err);
        return err;
    }

    err = restore_output_state(job_ws, core_ws);
    if (err) {
        (void)makepersistenterror(core_ws, err);
        return err;
    }

    job_ws->job_savedVDUstate[0] = 0;
    return NULL;
}

void managejob_resume(CoreJobWorkspace *job_ws_base,
                      CoreGlobalWorkspace *core_ws) {
    if (!job_ws_base || !core_ws) {
        return;
    }
    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)job_ws_base;

    if ((int32_t)job_ws->job_spritearea != -1) {
        _kernel_oserror *err = redirect_output(job_ws, core_ws);
        if (err) {
            (void)makepersistenterror(core_ws, err);
            return;
        }
    }

    _kernel_oserror *err = set_printer_ignore(job_ws);
    if (err) {
        (void)makepersistenterror(core_ws, err);
    }
}

_kernel_oserror *managejob_abort(CoreJobWorkspace *job_ws_base,
                                CoreGlobalWorkspace *core_ws) {
    if (!job_ws_base || !core_ws) {
        return NULL;
    }
    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)job_ws_base;

    uint32_t fatality = 2u;
#if Libra1
    fatality |= (1u << 24);
#endif
    return managejob_abortalt(job_ws, core_ws, fatality);
}
