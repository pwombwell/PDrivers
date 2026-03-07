#include "kernel.h"

#include "Core/PDriver.h"
#include "MiscOp.h"

#include "GlobalWS.h"
#include "Private.h"

#include "Core/Constants.h"
#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include "RLib/Error.h"

/* Error blocks from assembler. */
DECLARE_INTERNAT_ERROR_BLOCK(PrintBadMiscOp);

MAKE_INTERNAT_ERROR_BLOCK(PDumperTooOld, "TooOld");
MAKE_INTERNAT_ERROR_BLOCK(PDumperDuplicateModule, "DupPDNo");
MAKE_INTERNAT_ERROR_BLOCK(PDumperUndeclared, "PDUndec");
MAKE_INTERNAT_ERROR_BLOCK(PDumperInUse, "PDuUsed");

extern const uint32_t Module_Version;

extern const uint32_t PDriverMiscOp_DriverSpecific;
extern const uint32_t PDumperMiscOp_DumperSpecific;

static _kernel_oserror *miscop_removepdumper(CoreWS& ws,
                                           _kernel_swi_regs *args);

static _kernel_oserror *miscop_addpdumper(CoreWS& ws,
                                        _kernel_swi_regs *args) {
    PDriverWS *dp_ws = (PDriverWS *)&ws;

    uint32_t pdumper_number = args->r[1];
    uint32_t required_version = args->r[2];
    void *workspace = (void *)(uintptr_t)args->r[3];
    void *branch_table = (void *)(uintptr_t)args->r[4];
    uint32_t branch_mask = args->r[5];
    uint32_t strip_mask = args->r[6];

    if (required_version > Module_Version) {
        return LookupSingle(ws, ErrorBlock_PDumperTooOld);
    }

    _kernel_oserror *err = miscop_removepdumper(ws, args);
    if (err && err->errnum != ErrorBlock_PDumperUndeclared.errnum) {
        return err;
    }

    PDumperRecord *iter = dp_ws->pdumper_list.head();
    while (iter) {
        if (iter->number == pdumper_number) {
            return LookupSingle(ws, ErrorBlock_PDumperDuplicateModule);
        }
        iter = iter->next();
    }

    void *block;
    err = rma_claim(sizeof(PDumperRecord), block);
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

    dp_ws->pdumper_list.addHead(pdumper);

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
            err = configure_setdriver(&sd, ws);
            if (err) {
                return err;
            }
            dp_ws->pending_info_flag = 0;
        }
    }

    return nullptr;
}

static _kernel_oserror *miscop_removepdumper(CoreWS& ws,
                                           _kernel_swi_regs *args) {
    PDriverWS *dp_ws = (PDriverWS *)&ws;
    uint32_t pdumper_number = args->r[1];

    /* Check if the dumper is in use by any job. */
    CoreJobWS *job = ws.printjoblist;
    while (job) {
        JobWS *dp_job = (JobWS *)job;
        if (dp_job->job_pdumper_number == pdumper_number) {
            return LookupSingle(ws, ErrorBlock_PDumperInUse);
        }
        job = job->joblink;
    }

    PDumperRecord *iter = dp_ws->pdumper_list.head();
    while (iter) {
        if (iter->number == pdumper_number) {
            break;
        }
        iter = iter->next();
    }

    if (!iter) {
        return LookupSingle(ws, ErrorBlock_PDumperUndeclared);
    }

    _kernel_oserror *err = dp_ws->pdumper_list.remove(iter);
    if (err) {
        return err;
    }

    if (dp_ws->printer_pdumper_number == pdumper_number) {
        dp_ws->printer_pdumper_number = (uint32_t)-1;
        dp_ws->printer_pdumper_pointer = 0;
        dp_ws->pending_pdumper_command[0] = 0;
    }

    return nullptr;
}

static void miscop_getpdumperstriptypemask(CoreWS& ws,
                                           _kernel_swi_regs *args) {
    PDriverWS *dp_ws = (PDriverWS *)&ws;
    uint32_t pdumper_number = args->r[1];

    PDumperRecord *iter = dp_ws->pdumper_list.head();
    while (iter) {
        if (iter->number == pdumper_number) {
            args->r[0] = iter->striptypemask;
            return;
        }
        iter = iter->next();
    }
}

_kernel_oserror *miscop_decode(uint32_t reason,
                              CoreWS& ws,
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

        _kernel_oserror *err = nullptr;
        if (ws.currenthandle != 0u && ws.currentws) {
            JobWS *job_ws = (JobWS *)ws.currentws;
            err = CallPDumperForJob(job_ws, ws, PDumperReason_MiscOp, &call);
        } else {
            err = CallPDumper(ws, PDumperReason_MiscOp, &call);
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
        return miscop_addpdumper(ws, args);
    case 1:
        return miscop_removepdumper(ws, args);
    case 2:
        miscop_getpdumperstriptypemask(ws, args);
        return nullptr;
    default:
        return LookupSingle(ws, ErrorBlock_PrintBadMiscOp);
    }
}
