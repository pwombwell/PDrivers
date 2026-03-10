#include "cmhg.h"

#include "PDriver.h"
#include "PDriverEntry.h"

#include "Colour.h"
#include "Constants.h"
#include "CtrlString.h"
#include "Device.h"
#include "Error.h"
#include "Job.h"
#include "JobManager.h"
#include "MsgCode.h"
#include "Sprite.h"
#include "OS.h"
#include "UserRectangle.h"
#include "Vdu5.h"
#include "Workspace.h"
#include "Wrch.h"

#include "RLib/Error.h"

#include <stddef.h>
#include <string.h>

/* Intercept helpers from assembler. */
extern _kernel_oserror *adjustintercept(CoreWS& ws);

static const char kBlankDescriptionToken[] = "none";

enum PDriverHandlerNumber {
    PDriverHandler_CheckFeatures = 2,
    PDriverHandler_PageSize = 3,
    PDriverHandler_SetPageSize = 4,
    PDriverHandler_SelectJob = 5,
    PDriverHandler_EndJob = 8,
    PDriverHandler_AbortJob = 9,
    PDriverHandler_Reset = 10,
    PDriverHandler_GiveRectangle = 11,
    PDriverHandler_DrawPage = 12,
    PDriverHandler_GetRectangle = 13,
    PDriverHandler_CancelJob = 14,
    PDriverHandler_CancelJobWithError = 18,
    PDriverHandler_SelectIllustration = 19,
    PDriverHandler_DeclareFont = 21,
    PDriverHandler_MiscOp = 26,
    PDriverHandler_MiscOpForDriver = 27
};

enum PDriverMiscOpReason {
    PDriverMiscOpReason_AddFont = 0,
    PDriverMiscOpReason_RemoveFonts = 1,
    PDriverMiscOpReason_EnumerateFonts = 2
};

static CoreWS& coreWs(void* pw)
{
    return *(CoreWS*)pw;
}

static FontBlockList& miscop_fontList(CoreWS& ws);


static void defaultdotpattern(CoreJobWS *core_job_ws)
{
    memset(core_job_ws->dottedpattern, 0xAA, sizeof(core_job_ws->dottedpattern));
    core_job_ws->dottedlength = 8;
}

// Subroutine to put the default "output directed to screen" parameters in
// the four word area pointed to by R0.
static void setscreenparams(OSSpriteOp::VDUContext& params) {
    params.setToScreen();
}

static _kernel_oserror *selectjob_copyfontlist(CoreWS& ws,
                                              CoreJobWS *job_ws)
{
    return ws.fontlist.copy(job_ws->jobfontlist);
}

static _kernel_oserror* miscop_addfont(const _kernel_swi_regs& regs,
                                       CoreWS& ws)
{
    FontBlockAddRequest request;
    request.riscosName = CtrlString((const char *)(uintptr_t)regs.r[1]);
    request.alienName = CtrlString((const char *)(uintptr_t)regs.r[2]);
    request.resourceFlags = FontBlockResourceFlags(regs.r[3]);
    request.addFlags = FontBlockAddFlags(regs.r[4]);

    return miscop_fontList(ws).addFont(ws, request);
}

static _kernel_oserror* miscop_removefonts(CoreWS& ws)
{
    return miscop_fontList(ws).empty();
}

static _kernel_oserror* miscop_enumfonts(_kernel_swi_regs& regs,
                                         CoreWS& ws)
{
    FontBlockEnumeration enumeration;
    enumeration.buffer = (FontBlockEnumerationRecord*)(uintptr_t)regs.r[1];
    enumeration.remainingSize = regs.r[2];
    enumeration.handle = regs.r[3];

    miscop_fontList(ws).enumerate(enumeration);

    regs.r[1] = (uint32_t)(uintptr_t)enumeration.buffer;
    regs.r[2] = enumeration.remainingSize;
    regs.r[3] = enumeration.handle;
    return nullptr;
}

static _kernel_oserror *getrectangle_shared(CoreWS& ws,
                                           CoreJobWS *core_job_ws,
                                           _kernel_swi_regs *regs,
                                           _kernel_oserror *err)
{
    int32_t copies = (int32_t)regs->r[0];
    uint32_t rect_id = 0;
    int32_t left = 0;
    int32_t bottom = 0;
    int32_t right = 0;
    int32_t top = 0;

    if (!err) {
        err = pagebox_nextbox(copies,
                              &copies,
                              &rect_id,
                              &left,
                              &bottom,
                              &right,
                              &top,
                              ws);
    }

    _kernel_oserror* escape_err = disableandcheckescapes(ws);
    if (escape_err)
        err = escape_err;

    if (err)
        return makepersistenterror(ws, err);

    if (copies == 0) {
        _kernel_oserror *clear_err = clearrectangles(core_job_ws);
        if (clear_err) {
            clear_err = makepersistenterror(ws, clear_err);
            regs->r[0] = (uint32_t)(uintptr_t)clear_err;
            return clear_err;
        }
        core_job_ws->disabled = (uint8_t)disabled_nopage;
        core_job_ws->copiestodo = 0;
        regs->r[0] = 0;
        return nullptr;
    }

    if (ws.counting_pass != 0u) {
        int32_t *out = (int32_t *)(uintptr_t)regs->r[1];
        if (out) {
            out[0] = left;
            out[1] = bottom;
            out[2] = right;
            out[3] = top;
        }
        core_job_ws->disabled = 0;
        core_job_ws->copiestodo = (uint32_t)copies;
        regs->r[0] = ((uint32_t)copies) | (1u << 24);
        regs->r[2] = rect_id;
        return nullptr;
    }

    int32_t off_x = core_job_ws->usersoffset[0];
    int32_t off_y = core_job_ws->usersoffset[1];
    left += off_x;
    bottom += off_y;
    right += off_x;
    top += off_y;

    int32_t *out = (int32_t *)(uintptr_t)regs->r[1];
    if (out) {
        out[0] = left;
        out[1] = bottom;
        out[2] = right;
        out[3] = top;
    }

    err = wrch_defaultbox(ws);
    if (!err) {
        defaultdotpattern(core_job_ws);
    }
    if (!err) {
        core_job_ws->currentsprite[0] = -1;
    }
    if (!err) {
        err = pagebox_cleartobg(ws);
    }
    if (!err) {
        core_job_ws->screenVars.bgmode = 0;
        uint32_t gcol = (uint32_t)core_job_ws->screenVars.bggcol;
        gcol = (gcol & 0x00FFFFFFu) | 0x80000000u;
        core_job_ws->screenVars.bggcol = (int32_t)gcol;
        core_job_ws->screenVars.bgrgb = (int32_t)core_job_ws->usersbg;
    }
    if (!err) {
        err = initvdu5info(ws);
    }

    if (err) {
        return makepersistenterror(ws, err);
    }

    core_job_ws->disabled = 0;
    core_job_ws->copiestodo = (uint32_t)copies;
    regs->r[0] = (uint32_t)copies;
    regs->r[2] = rect_id;
    return nullptr;
}

static _kernel_oserror *selectjob_common(_kernel_swi_regs *regs,
                                        CoreWS& ws,
                                        uint8_t illustration)
{
    uint32_t new_handle = regs->r[0];
    uint32_t old_handle = ws.currenthandle;
    CoreJobWS* old_ws = ws.currentws;
    CoreJobWS* job_ws = nullptr;
    CoreJobWS** link_ptr = nullptr;
    CoreJobWS* new_job = nullptr;
    size_t i = 0;
    uint32_t r0 = 0;
    uint32_t r1 = 0;
    uint32_t r2 = 0;
    uint32_t r3 = 0;

    if (new_handle == old_handle)
        return nullptr;

    _kernel_oserror *err = nullptr;

    if (old_handle != 0u) {
        err = managejob_suspend(old_ws, ws);
#if DevelopmentChecks
        if (err) {
            (void)adjustintercept(ws);

            return err;
        }
#endif
    }

    if (new_handle == 0u) {
        ws.currenthandle = 0;
        ws.currentws = nullptr;

        err = adjustintercept(ws);

        if (!err)
            regs->r[0] = old_handle;

        return err;
    }

    if (findjob(ws, new_handle, &job_ws, &link_ptr)) {
        ws.currenthandle = new_handle;
        ws.currentws = job_ws;
        managejob_resume(job_ws, ws);

        err = adjustintercept(ws);

        if (!err)
            regs->r[0] = old_handle;

        return err;
    }

    err = managejob_allocate(ws, new_job);
    if (err)
        goto selectjob_previousjob;

    new_job->jobhandle = new_handle;
    new_job->joblink = ws.printjoblist;
    new_job->copiestodo = 0;
    new_job->rectlist.init();
    ws.printjoblist = new_job;

    new_job->jobfontlist.init();
    new_job->illustrationjob = illustration;

    ws.currenthandle = new_handle;
    ws.currentws = new_job;

    new_job->info.pixelResX = ws.globalInfo.pixelResX;
    new_job->info.pixelResY = ws.globalInfo.pixelResY;
    new_job->info.features = ws.globalInfo.features;
    new_job->info.printerName = nullptr;
    new_job->info.htoneResX = ws.globalInfo.htoneResX;
    new_job->info.htoneResY = ws.globalInfo.htoneResY;
    new_job->info.printer = ws.globalInfo.printer;

    if (ws.globalInfo.printerName != nullptr) {
        void* block;
        if ((err = rma_claim(ws.globalInfo.nameLength, block)) != nullptr)
            goto selectjob_deallocateandpreviousjob;

        new_job->info.printer = block;
        new_job->info.printerName = (const char *)block;
        strcpy((char *)block, ws.globalInfo.printerName);
    }

    new_job->pageSize = ws.pageSize;

    new_job->persistenterror = 0;
    new_job->wrch().reset();
#if DoFontSpriteVdu
    new_job->doingfontplot = 0;
#endif

    setscreenparams(new_job->jobspriteparams);

    err = new_job->screenVars.readForCurrentMode();
    if (!err) {
        err = initvdu5info(ws);
    }
    if (err) {
        goto selectjob_deallocateandpreviousjob;
    }

    for (i = 0; i < (sizeof(new_job->fontpalette) / sizeof(new_job->fontpalette[0])); ++i) {
        new_job->fontpalette[i] = -1;
    }

    err = XFont_CurrentFont(r0, r1, r2, r3);
    if (!err) {
        err = font_fg(r1, ws);
    }
    if (!err) {
        err = font_bg(r2, ws);
    }
    if (!err) {
        new_job->fontcoloffset = (int32_t)r3;
        err = font_coloffset((int32_t)r3, ws);
    }
    if (err) {
        goto selectjob_deallocateandpreviousjob;
    }

    new_job->disabled = (uint8_t)disabled_nopage;
    new_job->numberofpages = 0;

    {
        _kernel_oserror *escape_err = enableescapes(ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }
    if (!err) {
        err = managejob_init((const char *)(uintptr_t)regs->r[1],
                             *new_job,
                             ws);
    }
    if (!err) {
        err = selectjob_copyfontlist(ws, new_job);
    }
    {
        _kernel_oserror *escape_err = disableandcheckescapes(ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }
    if (err)
        goto selectjob_deallocateandpreviousjob;

    err = adjustintercept(ws);
    if (!err)
        regs->r[0] = old_handle;

    return err;

selectjob_deallocateandpreviousjob:
    if (new_job) {
        (void)deletejob(ws, new_job, &ws.printjoblist);
    }

selectjob_previousjob:
    ws.currenthandle = old_handle;
    if (old_handle == 0u) {
        ws.currentws = nullptr;
    } else {
        ws.currentws = old_ws;
        managejob_resume(old_ws, ws);
    }

    err = adjustintercept(ws);

    if (!err)
        regs->r[0] = old_handle;

    return err;
}

// ----------------------------------------------------------------------------
//
//  SWI PDriver_Info implementation
//
//    Entry: -
//
//    Exit:  R0 (top 16 bits) identifies general type of printer driven.
//           R0 (bottom 16 bits) = 100 * version number of printer driver.
//           R1 = X pixel resolution of printer driven (pixels/inch).
//           R2 = Y pixel resolution of printer driven (pixels/inch).
//           R3 = features word:
//                Bit 0 set => colour
//                If bit 0 set, bit 1 set => full colour range not available.
//                Bit 2 set => only a discrete set of colours supported.
//                Bit 8 set => cannot handle filled shapes well.
//                Bit 9 set => cannot handle thick lines well.
//                Bit 10 set => cannot handle overwriting well.
//                Bit 11 set => can handle transformed sprite plotting.
//                Bit 12 set => can handle new Font Manager features (transforms, encodings etc..).
//                Bit 13 set => can handle new DrawPage features (flag byte in R0)
//                Bit 24 set => supports the PDriver_ScreenDump call.
//                Bit 25 set => supports arbitrary transformations (else only
//                              axis-preserving ones).
//                Bit 26 set => supports the PDriver_InsertIllustration call.
//                Bit 27 set => supports the PDriver_MiscOp call.
//                Bit 28 set => supports the PDriver_SetDevice call.
//                Bit 29 set => supports the PDriver_DeclareFont call.
//
//           R4 -> adjectival description of printers supported (a maximum of
//                20 characters ???, excluding the zero-termination).
//           R5 = X halftone resolution (repeats/inch). If no halftoning is
//                done, this is equal to the value returned in R1.
//           R6 = Y halftone resolution (repeats/inch). If no halftoning is
//                done, this is equal to the value returned in R2.
//           R7 identifies a specific configured printer and is zero unless it
//              has been changed via PDriver_SetInfo.
//
//  Some of these values can be changed by the PDriver_SetInfo call. If
//  PDriver_Info is called while a print job is selected, the values returned
//  are those that were in effect when that print job was started (i.e. when
//  it was first selected using PDriver_SelectJob). If PDriver_Info is called
//  when no print job is active, the values returned are the current ones.
//
//  Initially, these values should be correct for some standard printer within
//  the class of printers supported by the printer driver.
//
// ----------------------------------------------------------------------------
_kernel_oserror *PDriver_Info_Handler(int number, _kernel_swi_regs *regs, void *pw)
{
    CoreWS& ws = coreWs(pw);
    (void)number;

    const CoreJobWS *job_ws =
        (ws.currenthandle != 0u) ? ws.currentws : nullptr;

    // If no print job active, use global values, else local
    if (!job_ws)
{
        regs->r[1] = ws.globalInfo.pixelResX;
        regs->r[2] = ws.globalInfo.pixelResY;
        regs->r[3] = ws.globalInfo.features;
        regs->r[4] = (uint32_t)(uintptr_t)ws.globalInfo.printerName;
        regs->r[5] = ws.globalInfo.htoneResX;
        regs->r[6] = ws.globalInfo.htoneResY;
        regs->r[7] = (uint32_t)(uintptr_t)ws.globalInfo.printer;
    } else {
        regs->r[1] = job_ws->info.pixelResX;
        regs->r[2] = job_ws->info.pixelResY;
        regs->r[3] = job_ws->info.features;
        regs->r[4] = (uint32_t)(uintptr_t)job_ws->info.printerName;
        regs->r[5] = job_ws->info.htoneResX;
        regs->r[6] = job_ws->info.htoneResY;
        regs->r[7] = (uint32_t)(uintptr_t)job_ws->info.printer;
    }

    if (regs->r[4] == 0) {
        const char *token = nullptr;
        uint32_t length = 0;
        _kernel_oserror *err = LookupToken(ws,
                                          kBlankDescriptionToken,
                                          token,
                                          length);
        if (err)
            return err;

        ws.globalInfo.nameLength = length;
        {
            void *block;
            if ((err = rma_claim(length, block)) != nullptr)
                return err;

            ws.globalInfo.printerName = (char *)block;
            CtrlString(token).copyAsNul((char *)block);
            regs->r[4] = (uint32_t)(uintptr_t)ws.globalInfo.printerName;
        }
    }

    regs->r[0] = ((uint32_t)PrinterNumber << 16) + (uint32_t)VersionNumber;
    return nullptr;
}

// ----------------------------------------------------------------------------
//
//  SWI PDriver_SetInfo implementation
//
//    Entry: R1 = X pixel resolution of printer driven (pixels/inch).
//           R2 = Y pixel resolution of printer driven (pixels/inch).
//           R3 (bit 0) is zero to set monochrome, 1 to set colour. The other
//                bits of R3 are currently ignored.
//           R4 = pointer to printer name
//           R5 = X halftone resolution (repeats/inch). If no halftoning is
//                to be done, this should be equal to the value in R1.
//           R6 = Y halftone resolution (repeats/inch). If no halftoning is
//                to be done, this should be equal to the value in R2.
//           R7 identifies a specific configured printer.
//
//    Exit:  -
//
//  This call should be used to reconfigure the printer driver for a specific
//  printer within the general class of printers it supports (e.g. an Apple
//  LaserWriter within the class of PostScript printers). Note that it only
//  affects print jobs started after it is called - existing print jobs use
//  whatever values were in effect when they were started.
//
// ----------------------------------------------------------------------------
_kernel_oserror *PDriver_SetInfo_Handler(int number, _kernel_swi_regs *regs, void *pw)
{
    (void)number;
    CoreWS& ws = coreWs(pw);
    _kernel_oserror *err;

    if ((err = configure_vetinfo(&regs->r[0])) != nullptr)
        return err;

    // Only allow colour/monochrome bit modification
    int features = ws.globalInfo.features & ~PDriverInfo::Colour_Colour;
    features |= regs->r[3] & PDriverInfo::Colour_Colour;
    ws.globalInfo.features = (PDriverInfo::Features)features;

    ws.globalInfo.pixelResX = regs->r[1];
    ws.globalInfo.pixelResY = regs->r[2];
    ws.globalInfo.htoneResX = regs->r[5];
    ws.globalInfo.htoneResY = regs->r[6];
    ws.globalInfo.printer = (void *)(uintptr_t)regs->r[7];

    if (ws.globalInfo.printerName) {
        if ((err = rma_free(ws.globalInfo.printerName)) != nullptr)
            return err;

        ws.globalInfo.printerName = nullptr;
    }

    if (regs->r[4] == 0)
        return nullptr;

    CtrlString printerName((const char *)(uintptr_t)regs->r[4]);
    ws.globalInfo.nameLength = printerName.size();

    return printerName.strdup(ws.globalInfo.printerName);
}

static _kernel_oserror* PDriver_CheckFeatures(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    uint32_t mask = regs->r[0];
    uint32_t value = regs->r[1];
    uint32_t features = (ws.currenthandle == 0u)
        ? ws.globalInfo.features
        : ws.currentws->info.features;

    if ((features & mask) != (value & mask))
        return configure_makeerror(mask, value, features, ws);

    return nullptr;
}

static _kernel_oserror* PDriver_PageSize(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    const CoreJobWS *job_ws =
        (ws.currenthandle != 0u) ? ws.currentws : nullptr;

    regs->r[1] = job_ws ? job_ws->pageSize.width : ws.pageSize.width;
    regs->r[2] = job_ws ? job_ws->pageSize.height : ws.pageSize.height;
    regs->r[3] = job_ws ? job_ws->pageSize.leftX : ws.pageSize.leftX;
    regs->r[4] = job_ws ? job_ws->pageSize.bottomY : ws.pageSize.bottomY;
    regs->r[5] = job_ws ? job_ws->pageSize.rightX : ws.pageSize.rightX;
    regs->r[6] = job_ws ? job_ws->pageSize.topY : ws.pageSize.topY;
    return nullptr;
}

static _kernel_oserror* PDriver_SetPageSize(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    ws.pageSize.width = regs->r[1];
    ws.pageSize.height = regs->r[2];
    ws.pageSize.leftX = regs->r[3];
    ws.pageSize.bottomY = regs->r[4];
    ws.pageSize.rightX = regs->r[5];
    ws.pageSize.topY = regs->r[6];
    return nullptr;
}

static _kernel_oserror* PDriver_SelectIllustration(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    return selectjob_common(regs, ws, 1);
}

static _kernel_oserror* PDriver_SelectJob(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    return selectjob_common(regs, ws, 0);
}

static _kernel_oserror* PDriver_CurrentJob(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    regs->r[0] = ws.currenthandle;
    return nullptr;
}

static _kernel_oserror* PDriver_EndJob(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    uint32_t handle = regs->r[0];
    CoreJobWS *job_ws = nullptr;
    CoreJobWS **link_ptr = nullptr;
    _kernel_oserror *err = nullptr;

    if (!findjob(ws, handle, &job_ws, &link_ptr)) {
        err = LookupSingle(ws, ErrorBlock_PrintNoSuchJob);
        (void)adjustintercept(ws);

        return err;
    }

    CoreJobWS *saved_ws = ws.currentws;
    ws.currentws = job_ws;
    err = checkpersistenterror(ws);
    ws.currentws = saved_ws;
    if (err)
        return err;

    if (job_ws->illustrationjob != 0u && job_ws->numberofpages != 1u) {
        err = LookupSingle(ws, ErrorBlock_PrintNotOnePage);
    }
    if (!err && job_ws->copiestodo != 0u) {
        err = LookupSingle(ws, ErrorBlock_PrintPrintingPage);
    }

    {
        _kernel_oserror *escape_err = enableescapes(ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }
    if (!err) {
        err = managejob_finalise(job_ws, ws);
    }
    {
        _kernel_oserror *escape_err = disableandcheckescapes(ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }
    if (!err) {
        err = deletejob(ws, job_ws, link_ptr);
    }

    if (err) {
        ws.currentws = job_ws;
        err = makepersistenterror(ws, err);
        ws.currentws = saved_ws;

        return err;
    }

    if (ws.currenthandle == handle) {
        ws.currenthandle = 0;
        ws.currentws = nullptr;
        err = adjustintercept(ws);
        if (err)
            return err;

    }

    return nullptr;
}

static _kernel_oserror* PDriver_AbortJob(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    uint32_t handle = regs->r[0];
    CoreJobWS *job_ws = nullptr;
    CoreJobWS **link_ptr = nullptr;
    _kernel_oserror *err = nullptr;

    if (!findjob(ws, handle, &job_ws, &link_ptr))
        return LookupSingle(ws, ErrorBlock_PrintNoSuchJob);

    _kernel_oserror *abort_err = managejob_abort(job_ws, ws);
    _kernel_oserror *del_err = deletejob(ws, job_ws, link_ptr);
    if (!err && abort_err) {
        err = abort_err;
    }
    if (!err && del_err) {
        err = del_err;
    }

    if (!err) {
        ws.counting_pass = 0;
        if (ws.currenthandle == handle) {
            ws.currenthandle = 0;
            ws.currentws = nullptr;
        }
    }

    _kernel_oserror *adj_err = adjustintercept(ws);
    if (!err && adj_err) {
        err = adj_err;
    }

    return err;
}

static _kernel_oserror* PDriver_Reset(_kernel_swi_regs *regs, void *pw)
{
    (void)regs;

    CoreWS& ws = coreWs(pw);

    _kernel_oserror *err = nullptr;
    while (ws.printjoblist && !err) {
        CoreJobWS *job_ws = ws.printjoblist;
        _kernel_oserror *abort_err = managejob_abort(job_ws, ws);
        _kernel_oserror *del_err = deletejob(ws, job_ws, &ws.printjoblist);
        if (!err && abort_err) {
            err = abort_err;
        }
        if (!err && del_err) {
            err = del_err;
        }
    }

    ws.currenthandle = 0;
    ws.currentws = nullptr;

    _kernel_oserror *adj_err = adjustintercept(ws);
    if (!err && adj_err) {
        err = adj_err;
    }

    if (!err)
        err = ws.fontlist.empty();

    return err;
}

static _kernel_oserror* PDriver_GiveRectangle(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);
    _kernel_oserror *err = nullptr;

    if (ws.currenthandle == 0u)
        return LookupSingle(ws, ErrorBlock_PrintNoJobSelected);

    CoreJobWS *job_ws = ws.currentws;
    err = checkpersistenterror(ws);
    if (err)
        return err;

    if (job_ws->copiestodo != 0u) {
        err = LookupSingle(ws, ErrorBlock_PrintPrintingPage);
        err = makepersistenterror(ws, err);
        return err;
    }

    void *block;
    if ((err = rma_claim(sizeof(UserRectangle), block)) != nullptr)
        return makepersistenterror(ws, err);

    UserRectangle *rect = (UserRectangle *)block;

    job_ws->rectlist.addTail(rect);

    rect->rectangleid = regs->r[0];
    rect->rectanglebg = regs->r[4];

    const int32_t *box = (const int32_t *)(uintptr_t)regs->r[1];
    int32_t left = box[0];
    int32_t bottom = box[1];
    int32_t right = box[2];
    int32_t top = box[3];

    rect->rectoffset[0] = left;
    rect->rectoffset[1] = bottom;
    rect->rectbox[0] = right - left;
    rect->rectbox[1] = top - bottom;

    const int32_t *transform = (const int32_t *)(uintptr_t)regs->r[2];
    memcpy(rect->recttransform, transform, sizeof(rect->recttransform));

    const int32_t *bottomleft = (const int32_t *)(uintptr_t)regs->r[3];
    rect->rectbottomleft[0] = bottomleft[0];
    rect->rectbottomleft[1] = bottomleft[1];

    return nullptr;
}

static _kernel_oserror* PDriver_DrawPage(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    if (ws.currenthandle == 0u)
        return LookupSingle(ws, ErrorBlock_PrintNoJobSelected);

    CoreJobWS *job_ws = ws.currentws;
    _kernel_oserror *err = checkpersistenterror(ws);
    if (err)
        return err;

    if (job_ws->copiestodo != 0u) {
        err = LookupSingle(ws, ErrorBlock_PrintPrintingPage);
    }

    if (!err && (regs->r[0] & 0xFE000000u) != 0u) {
        err = LookupSingle(ws, ErrorBlock_PrintInvalidCopies);
    }

    if (!err) {
        uint32_t flags = regs->r[0] & 0xFF000000u;
        regs->r[0] -= flags;
        ws.counting_pass = (flags & 0x01000000u) ? 1u : 0u;
    }

    if (!err) {
        uint32_t pages = job_ws->numberofpages + 1u;
        job_ws->numberofpages = pages;
        if (pages != 1u && job_ws->illustrationjob != 0u) {
            err = LookupSingle(ws, ErrorBlock_PrintNotOnePage);
        }
    }

    {
        _kernel_oserror *escape_err = enableescapes(ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }

    if (!err) {
        err = pagebox_setup((int32_t)regs->r[0],
                            (int32_t)regs->r[2],
                            (const char *)(uintptr_t)regs->r[3],
                            ws);
    }

    return getrectangle_shared(ws, job_ws, regs, err);
}

static _kernel_oserror* PDriver_GetRectangle(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    if (ws.currenthandle == 0u)
        return LookupSingle(ws, ErrorBlock_PrintNoJobSelected);

    CoreJobWS *job_ws = ws.currentws;
    _kernel_oserror *err = checkpersistenterror(ws);
    if (err)
        return err;

    if (job_ws->copiestodo == 0u) {
        err = LookupSingle(ws, ErrorBlock_PrintNoCurrentPage);
    }

    if (!err) {
        err = vdu5_flush(ws);
    }

    {
        _kernel_oserror *escape_err = enableescapes(ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }

    if (!err) {
        regs->r[0] = job_ws->copiestodo;
    }
    return getrectangle_shared(ws, job_ws, regs, err);
}

static _kernel_oserror* PDriver_CancelJob(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    uint32_t handle = regs->r[0];
    CoreJobWS *job_ws = nullptr;
    CoreJobWS **link_ptr = nullptr;

    if (!findjob(ws, handle, &job_ws, &link_ptr)) {
        return LookupSingle(ws, ErrorBlock_PrintNoSuchJob);
    }

    _kernel_oserror *err = LookupSingle(ws, ErrorBlock_PrintCancelled);
    CoreJobWS *saved_ws = ws.currentws;
    ws.currentws = job_ws;
    (void)makepersistentnosuffix(ws, err);
    ws.currentws = saved_ws;

    return nullptr;
}

static _kernel_oserror* PDriver_EnumerateJobs(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    uint32_t prev = regs->r[0];
    CoreJobWS *job_ws = nullptr;
    CoreJobWS **link_ptr = nullptr;

    if (prev == 0u) {
        job_ws = ws.printjoblist;
    } else if (!findjob(ws, prev, &job_ws, &link_ptr)) {
        return LookupSingle(ws, ErrorBlock_PrintNoSuchJob);
    } else {
        job_ws = job_ws ? job_ws->joblink : nullptr;
    }

    regs->r[0] = job_ws ? job_ws->jobhandle : 0u;
    return nullptr;
}

static _kernel_oserror* PDriver_CancelJobWithError(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    uint32_t handle = regs->r[0];
    CoreJobWS *job_ws = nullptr;
    CoreJobWS **link_ptr = nullptr;

    if (!findjob(ws, handle, &job_ws, &link_ptr)) {
        return LookupSingle(ws, ErrorBlock_PrintNoSuchJob);
    }

    _kernel_oserror *err = (_kernel_oserror *)(uintptr_t)regs->r[1];
    CoreJobWS *saved_ws = ws.currentws;
    ws.currentws = job_ws;
    (void)makepersistentnosuffix(ws, err);
    ws.currentws = saved_ws;
    return nullptr;
}

static _kernel_oserror* PDriver_DeclareFont(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    if (ws.currenthandle == 0u) {
        return LookupSingle(ws, ErrorBlock_PrintNoJobSelected);
    }

    CoreJobWS *job_ws = ws.currentws;
    _kernel_oserror *err = checkpersistenterror(ws);
    if (err)
        return err;

    if (job_ws->copiestodo != 0u)
        return LookupSingle(ws, ErrorBlock_PrintNoCurrentPage);

    uint32_t handle = regs->r[0];
    uint32_t flags = regs->r[2];

    const char *name_ptr = (const char *)(uintptr_t)regs->r[1];

    void *temp_block = nullptr;

    if (handle != 0u) {
        uint32_t size_bytes = 0;
        err = XFont_ReadDefnSize((int32_t)handle, 0x4C4C5546u, &size_bytes);
        if (err)
            return err;

        err = rma_claim(size_bytes, temp_block);
        if (err)
            return err;

        int32_t size_x = 0;
        int32_t size_y = 0;
        err = XFont_ReadDefn((int32_t)handle,
                             (char *)temp_block,
                             0x4C4C5546u,
                             &size_x,
                             &size_y);
        if (err) {
            rma_free(temp_block);
            return err;
        }
        name_ptr = (const char *)temp_block;
    }

    err = font_declare(name_ptr, flags, ws);
    if (temp_block) {
        (void)rma_free(temp_block);
    }

    return err;
}

_kernel_oserror* PDriver_CheckFeatures_Handler(int number,
                                               _kernel_swi_regs* regs,
                                               void* pw)
{
    (void)number;
    return PDriver_CheckFeatures(regs, pw);
}

_kernel_oserror* PDriver_PageSize_Handler(int number,
                                          _kernel_swi_regs* regs,
                                          void* pw)
{
    (void)number;
    return PDriver_PageSize(regs, pw);
}

_kernel_oserror* PDriver_SetPageSize_Handler(int number,
                                             _kernel_swi_regs* regs,
                                             void* pw)
{
    (void)number;
    return PDriver_SetPageSize(regs, pw);
}

_kernel_oserror* PDriver_CreateJob_Handler(int number,
                                           _kernel_swi_regs* regs,
                                           void* pw)
{
    if (number == PDriverHandler_SelectIllustration)
        return PDriver_SelectIllustration(regs, pw);

    return PDriver_SelectJob(regs, pw);
}

_kernel_oserror* PDriver_EndJob_Handler(int number,
                                        _kernel_swi_regs* regs,
                                        void* pw)
{
    (void)number;
    return PDriver_EndJob(regs, pw);
}

_kernel_oserror* PDriver_AbortJob_Handler(int number,
                                          _kernel_swi_regs* regs,
                                          void* pw)
{
    (void)number;
    return PDriver_AbortJob(regs, pw);
}

_kernel_oserror* PDriver_Reset_Handler(int number,
                                       _kernel_swi_regs* regs,
                                       void* pw)
{
    (void)number;
    return PDriver_Reset(regs, pw);
}

_kernel_oserror* PDriver_GiveRectangle_Handler(int number,
                                               _kernel_swi_regs* regs,
                                               void* pw)
{
    (void)number;
    return PDriver_GiveRectangle(regs, pw);
}

_kernel_oserror* PDriver_DrawPage_Handler(int number,
                                          _kernel_swi_regs* regs,
                                          void* pw)
{
    (void)number;
    return PDriver_DrawPage(regs, pw);
}

_kernel_oserror* PDriver_GetRectangle_Handler(int number,
                                              _kernel_swi_regs* regs,
                                              void* pw)
{
    (void)number;
    return PDriver_GetRectangle(regs, pw);
}

_kernel_oserror* PDriver_CancelJob_Handler(int number,
                                           _kernel_swi_regs* regs,
                                           void* pw)
{
    if (number == PDriverHandler_CancelJobWithError)
        return PDriver_CancelJobWithError(regs, pw);

    return PDriver_CancelJob(regs, pw);
}

_kernel_oserror* PDriver_DeclareFont_Handler(int number,
                                             _kernel_swi_regs* regs,
                                             void* pw)
{
    (void)number;
    return PDriver_DeclareFont(regs, pw);
}

static FontBlockList& miscop_fontList(CoreWS& ws)
{
    return (ws.currenthandle != 0) ? ws.currentws->jobfontlist : ws.fontlist;
}

// ----------------------------------------------------------------------------
// 
//  SWI PDriver_MiscOp implementation
// 
//    Entry: R0  = reason code
//                        0 => add font
//                        1 => remove fonts
//                        2 => enumerate fonts
// 
//    Exit:  V set, r0 -> error block.
//           V clear, depends on reason code.
// 
//  This code allows the handling of the MiscOp operations supported by the printer
//  drivers.  All reason codes with bit 31 clear are processed by the printer independant
//  code, others are passed to the printer dependant code to be processed.
// 
//  When a job is selected then these functions take effect on that job, otherwise
//  they effect the current global settings.
// 
// ----------------------------------------------------------------------------
_kernel_oserror* PDriver_MiscOp_Handler(int, _kernel_swi_regs* regs, void* pw)
{
    CoreWS& ws = coreWs(pw);

    uint32_t reason = regs->r[0];

    // If bit 31 set then pass to device specific code
    if ((reason & TopBit) != 0u)
        return miscop_decode(reason, regs, ws);

    _kernel_oserror *err;

    switch (reason) {
    case PDriverMiscOpReason_AddFont:
        err = miscop_addfont(*regs, ws);
        break;

    case PDriverMiscOpReason_RemoveFonts:
        err = miscop_removefonts(ws);
        break;

    case PDriverMiscOpReason_EnumerateFonts:
        err = miscop_enumfonts(*regs, ws);
        break;

    default:
        err = LookupSingle(ws, ErrorBlock_PrintBadMiscOp);
        break;
    }

    return err;
}
