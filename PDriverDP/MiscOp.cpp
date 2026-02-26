#include "PDriverDP/MiscOp.h"

#include "Core/Constants.h"
#include "Core/MsgCode.h"
#include "Core/OS.h"
#include "PDriverDP/GlobalWS.h"
#include "PDriverDP/Private.h"

/* Error blocks from assembler. */
extern const _kernel_oserror ErrorBlock_PrintBadMiscOp;
extern const _kernel_oserror ErrorBlock_PDumperTooOld;
extern const _kernel_oserror ErrorBlock_PDumperDuplicateModule;
extern const _kernel_oserror ErrorBlock_PDumperUndeclared;
extern const _kernel_oserror ErrorBlock_PDumperInUse;

extern const uint32_t Module_Version;
extern const uint32_t ModHandReason_Claim;
extern const uint32_t ModHandReason_Free;

extern const uint32_t PDriverMiscOp_DriverSpecific;
extern const uint32_t PDumperMiscOp_DumperSpecific;

static _kernel_oserror *miscop_removepdumper(CoreGlobalWorkspace *core_ws,
                                           _kernel_swi_regs *args);

static _kernel_oserror *miscop_addpdumper(CoreGlobalWorkspace *core_ws,
                                        _kernel_swi_regs *args) {
    PDriverDPGlobalWorkspace *dp_ws = (PDriverDPGlobalWorkspace *)core_ws;

    uint32_t pdumper_number = args->r[1];
    uint32_t required_version = args->r[2];
    void *workspace = (void *)(uintptr_t)args->r[3];
    void *branch_table = (void *)(uintptr_t)args->r[4];
    uint32_t branch_mask = args->r[5];
    uint32_t strip_mask = args->r[6];

    if (required_version > Module_Version) {
        return LookupSingle(core_ws, &ErrorBlock_PDumperTooOld);
    }

    _kernel_oserror *err = miscop_removepdumper(core_ws, args);
    if (err && err->errnum != ErrorBlock_PDumperUndeclared.errnum) {
        return err;
    }

    PDumperRecord *iter = (PDumperRecord *)(uintptr_t)dp_ws->pdumper_list;
    while (iter) {
        if (iter->number == pdumper_number) {
            return LookupSingle(core_ws, &ErrorBlock_PDumperDuplicateModule);
        }
        iter = iter->next;
    }

    void *block = NULL;
    err = XOS_Module(ModHandReason_Claim, NULL, (uint32_t)sizeof(PDumperRecord), &block);
    if (err) {
        return err;
    }

    PDumperRecord *pdumper = (PDumperRecord *)block;
    pdumper->number = pdumper_number;
    pdumper->version = required_version;
    pdumper->workspace = workspace;
    pdumper->branch_table = branch_table;
    pdumper->branches = branch_mask;
    pdumper->striptypemask = strip_mask;

    pdumper->next = (PDumperRecord *)(uintptr_t)dp_ws->pdumper_list;
    dp_ws->pdumper_list = (uint32_t)(uintptr_t)pdumper;

    if (dp_ws->printer_pdumper_number == pdumper_number) {
        dp_ws->printer_pdumper_pointer = (uint32_t)(uintptr_t)pdumper;

        if (dp_ws->pending_info_flag != 0) {
            CoreSetDriverArgs sd = {
                dp_ws->printer_pdumper_number,
                (uint32_t)(uintptr_t)dp_ws->pending_pdumper_command,
                (uint32_t)(uintptr_t)dp_ws->pending_info_data,
                (uint32_t)(uintptr_t)&dp_ws->printer_dump_depth,
                dp_ws->printer_configureword
            };
            err = configure_setdriver(&sd, core_ws);
            if (err) {
                return err;
            }
            dp_ws->pending_info_flag = 0;
        }
    }

    return NULL;
}

static _kernel_oserror *miscop_removepdumper(CoreGlobalWorkspace *core_ws,
                                           _kernel_swi_regs *args) {
    PDriverDPGlobalWorkspace *dp_ws = (PDriverDPGlobalWorkspace *)core_ws;
    uint32_t pdumper_number = args->r[1];

    /* Check if the dumper is in use by any job. */
    CoreJobWorkspace *job = core_ws->printjoblist;
    while (job) {
        PDriverDPJobWorkspace *dp_job = (PDriverDPJobWorkspace *)job;
        if (dp_job->job_pdumper_number == pdumper_number) {
            return LookupSingle(core_ws, &ErrorBlock_PDumperInUse);
        }
        job = job->joblink;
    }

    PDumperRecord *prev = NULL;
    PDumperRecord *iter = (PDumperRecord *)(uintptr_t)dp_ws->pdumper_list;
    while (iter) {
        if (iter->number == pdumper_number) {
            break;
        }
        prev = iter;
        iter = iter->next;
    }

    if (!iter) {
        return LookupSingle(core_ws, &ErrorBlock_PDumperUndeclared);
    }

    if (prev) {
        prev->next = iter->next;
    } else {
        dp_ws->pdumper_list = (uint32_t)(uintptr_t)iter->next;
    }

    _kernel_oserror *err = XOS_Module(ModHandReason_Free, iter, 0, NULL);
    if (err) {
        return err;
    }

    if (dp_ws->printer_pdumper_number == pdumper_number) {
        dp_ws->printer_pdumper_number = (uint32_t)-1;
        dp_ws->printer_pdumper_pointer = 0;
        dp_ws->pending_pdumper_command[0] = 0;
    }

    return NULL;
}

static void miscop_getpdumperstriptypemask(CoreGlobalWorkspace *core_ws,
                                           _kernel_swi_regs *args) {
    PDriverDPGlobalWorkspace *dp_ws = (PDriverDPGlobalWorkspace *)core_ws;
    uint32_t pdumper_number = args->r[1];

    PDumperRecord *iter = (PDumperRecord *)(uintptr_t)dp_ws->pdumper_list;
    while (iter) {
        if (iter->number == pdumper_number) {
            args->r[0] = iter->striptypemask;
            return;
        }
        iter = iter->next;
    }
}

_kernel_oserror *miscop_decode(uint32_t reason,
                              CoreGlobalWorkspace *core_ws,
                              _kernel_swi_regs *args) {
    uint32_t r0 = reason & ~TopBit;

    uint32_t pdumper_base = PDumperMiscOp_DumperSpecific - PDriverMiscOp_DriverSpecific;
    if (r0 >= pdumper_base) {
        PDumperCall call = {0};
        if (args) {
            call.r0 = r0;
            call.r1 = args->r[1];
            call.r2 = args->r[2];
            call.r3 = args->r[3];
            call.r4 = args->r[4];
            call.r5 = args->r[5];
            call.r6 = args->r[6];
            call.r7 = args->r[7];
        }

        _kernel_oserror *err = NULL;
        if (core_ws->currenthandle != 0u && core_ws->currentws) {
            PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)core_ws->currentws;
            err = CallPDumperForJob(job_ws, core_ws, PDumperReason_MiscOp, &call);
        } else {
            err = CallPDumper(core_ws, PDumperReason_MiscOp, &call);
        }

        if (args) {
            args->r[0] = call.r0;
            args->r[1] = call.r1;
            args->r[2] = call.r2;
            args->r[3] = call.r3;
            args->r[4] = call.r4;
            args->r[5] = call.r5;
            args->r[6] = call.r6;
            args->r[7] = call.r7;
        }
        return err;
    }

    switch (r0) {
    case 0:
        return miscop_addpdumper(core_ws, args);
    case 1:
        return miscop_removepdumper(core_ws, args);
    case 2:
        miscop_getpdumperstriptypemask(core_ws, args);
        return NULL;
    default:
        return LookupSingle(core_ws, &ErrorBlock_PrintBadMiscOp);
    }
}
