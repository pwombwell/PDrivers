#include "cmhg.h"

#include "PDriver.h"
#include "PDriverEntry.h"

#include "Colour.h"
#include "Constants.h"
#include "CtrlString.h"
#include "Device.h"
#include "Error.h"
#include "Intercept.h"
#include "Job.h"
#include "JobManager.h"
#include "MsgCode.h"
#include "OS.h"
#include "UserRectangle.h"
#include "Vdu5.h"
#include "Workspace.h"
#include "Wrch.h"

#include "RLib/OS/Error.h"

#include <stddef.h>
#include <string.h>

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

enum PDriverMiscOp {
    PDriverMiscOp_AddFont       = 0,
    PDriverMiscOp_RemoveFonts   = 1,
    PDriverMiscOp_ListFonts     = 2
};

static FontBlockList& miscop_fontList(CoreWS& ws);


static void defaultdotpattern(CoreJobWS *core_job_ws)
{
    memset(core_job_ws->dottedpattern, 0xAA, sizeof(core_job_ws->dottedpattern));
    core_job_ws->dottedlength = 8;
}

static MyError selectjob_copyfontlist(CoreWS& ws,
                                              CoreJobWS *job_ws)
{
    job_ws->jobfontlist.init();

    for (const FontBlock* block = ws.fontlist.head();
         block != nullptr;
         block = block->next())
    {
        FontBlock* copy = nullptr;
        MyError err = block->copy(copy);
        if (err)
            return err;

        job_ws->jobfontlist.addTail(copy);
    }

    return nullptr;
}

static MyError miscop_addfont(const _kernel_swi_regs& regs,
                                       CoreWS& ws)
{
    FontBlockAddRequest request;
    request.riscosName = CtrlString((const char *)(uintptr_t)regs.r[1]);
    request.alienName = CtrlString((const char *)(uintptr_t)regs.r[2]);
    request.resourceFlags = FontBlockResourceFlags(regs.r[3]);
    request.addFlags = FontBlockAddFlags(regs.r[4]);

    return miscop_fontList(ws).addFont(ws, request);
}

static MyError miscop_removefonts(CoreWS& ws)
{
    miscop_fontList(ws).empty();
    return nullptr;
}

static MyError miscop_enumfonts(_kernel_swi_regs& regs,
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

static MyError getrectangle_shared(CoreWS& ws,
                                           CoreJobWS *core_job_ws,
                                           _kernel_swi_regs *regs,
                                           MyError err)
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

    MyError escape_err = disableandcheckescapes(ws);
    if (escape_err)
        err = escape_err;

    if (err)
        return makepersistenterror(ws, err);

    if (copies == 0) {
        clearrectangles(core_job_ws);

        core_job_ws->disabled = Disabled_NoPage;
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
        core_job_ws->disabled = Disabled(0);
        core_job_ws->copiestodo = (uint32_t)copies;
        regs->r[0] = ((uint32_t)copies) | (1u << 24);
        regs->r[2] = rect_id;
        return nullptr;
    }

    int32_t off_x = core_job_ws->usersoffset.x.raw();
    int32_t off_y = core_job_ws->usersoffset.y.raw();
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
        core_job_ws->screenVars.bgmode = OS::GCOLAction(0);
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

    core_job_ws->disabled = Disabled(0);
    core_job_ws->copiestodo = (uint32_t)copies;
    regs->r[0] = (uint32_t)copies;
    regs->r[2] = rect_id;
    return nullptr;
}

static MyError selectjob_common(_kernel_swi_regs *regs,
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

    MyError err = nullptr;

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

    new_job->clearPersistentError();
    new_job->wrch().reset();
#if DoFontSpriteVdu
    new_job->doingfontplot = 0;
#endif

    new_job->jobspriteparams.setToScreen();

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

    new_job->disabled = Disabled_NoPage;
    new_job->numberofpages = 0;

    {
        MyError escape_err = enableescapes(ws);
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
        MyError escape_err = disableandcheckescapes(ws);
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
_kernel_oserror* PDriver_Info_Handler(int number, _kernel_swi_regs *regs, void *pw)
{
    CoreWS& ws = coreWs(pw);
    (void)number;
    MyError err = nullptr;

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
        MsgCode::ScopedOpen msgs(ws.messages);
        const char *token = nullptr;
        uint32_t length = 0;
        err = msgs.open();
        if (!err)
            err = (*msgs).lookupToken(kBlankDescriptionToken, token, length);
        if (err)
            return err.toKernelOSError();

        ws.globalInfo.nameLength = length;
        {
            void *block;
            if ((err = rma_claim(length, block)) != nullptr)
                return err.toKernelOSError();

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
_kernel_oserror* PDriver_SetInfo_Handler(int number, _kernel_swi_regs *regs, void *pw)
{
    (void)number;
    CoreWS& ws = coreWs(pw);
    MyError err;

    if ((err = configure_vetinfo(&regs->r[0])) != nullptr)
        return err.toKernelOSError();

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
            return err.toKernelOSError();

        ws.globalInfo.printerName = nullptr;
    }

    if (regs->r[4] == 0)
        return nullptr;

    CtrlString printerName((const char *)(uintptr_t)regs->r[4]);
    ws.globalInfo.nameLength = printerName.size();

    void* block = nullptr;
    err = rma_claim(ws.globalInfo.nameLength, block);
    if (err != nullptr)
        return err.toKernelOSError();

    ws.globalInfo.printerName = (char*)block;
    printerName.copyAsNul((char*)ws.globalInfo.printerName);
    return nullptr;
}

static MyError PDriver_CheckFeatures(_kernel_swi_regs *regs, void *pw) {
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

static MyError PDriver_PageSize(_kernel_swi_regs *regs, void *pw) {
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

static MyError PDriver_SetPageSize(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    ws.pageSize.width = regs->r[1];
    ws.pageSize.height = regs->r[2];
    ws.pageSize.leftX = regs->r[3];
    ws.pageSize.bottomY = regs->r[4];
    ws.pageSize.rightX = regs->r[5];
    ws.pageSize.topY = regs->r[6];
    return nullptr;
}

static MyError PDriver_SelectIllustration(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    return selectjob_common(regs, ws, 1);
}

static MyError PDriver_SelectJob(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    return selectjob_common(regs, ws, 0);
}

static MyError PDriver_CurrentJob(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    regs->r[0] = ws.currenthandle;
    return nullptr;
}

static MyError PDriver_EndJob(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    uint32_t handle = regs->r[0];
    CoreJobWS *job_ws = nullptr;
    CoreJobWS **link_ptr = nullptr;
    MyError err = nullptr;

    if (!findjob(ws, handle, &job_ws, &link_ptr)) {
        err = ws.messages.lookupSingle(ErrorBlock_PrintNoSuchJob);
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
        err = ws.messages.lookupSingle(ErrorBlock_PrintNotOnePage);
    }
    if (!err && job_ws->copiestodo != 0u) {
        err = ws.messages.lookupSingle(ErrorBlock_PrintPrintingPage);
    }

    {
        MyError escape_err = enableescapes(ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }
    if (!err) {
        err = managejob_finalise(job_ws, ws);
    }
    {
        MyError escape_err = disableandcheckescapes(ws);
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

static MyError PDriver_AbortJob(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    uint32_t handle = regs->r[0];
    CoreJobWS *job_ws = nullptr;
    CoreJobWS **link_ptr = nullptr;
    MyError err = nullptr;

    if (!findjob(ws, handle, &job_ws, &link_ptr))
        return ws.messages.lookupSingle(ErrorBlock_PrintNoSuchJob);

    MyError abort_err = managejob_abort(job_ws, ws);
    MyError del_err = deletejob(ws, job_ws, link_ptr);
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

    MyError adj_err = adjustintercept(ws);
    if (!err && adj_err) {
        err = adj_err;
    }

    return err;
}

static MyError PDriver_Reset(_kernel_swi_regs *regs, void *pw)
{
    (void)regs;

    CoreWS& ws = coreWs(pw);

    MyError err = nullptr;
    while (ws.printjoblist && !err) {
        CoreJobWS *job_ws = ws.printjoblist;
        MyError abort_err = managejob_abort(job_ws, ws);
        MyError del_err = deletejob(ws, job_ws, &ws.printjoblist);
        if (!err && abort_err) {
            err = abort_err;
        }
        if (!err && del_err) {
            err = del_err;
        }
    }

    ws.currenthandle = 0;
    ws.currentws = nullptr;

    MyError adj_err = adjustintercept(ws);
    if (!err && adj_err) {
        err = adj_err;
    }

    if (!err)
        ws.fontlist.empty();

    return err;
}

static MyError PDriver_GiveRectangle(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);
    MyError err = nullptr;

    if (ws.currenthandle == 0u)
        return ws.messages.lookupSingle(ErrorBlock_PrintNoJobSelected);

    CoreJobWS *job_ws = ws.currentws;
    err = checkpersistenterror(ws);
    if (err)
        return err;

    if (job_ws->copiestodo != 0u) {
        err = ws.messages.lookupSingle(ErrorBlock_PrintPrintingPage);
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

static MyError PDriver_DrawPage(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    if (ws.currenthandle == 0u)
        return ws.messages.lookupSingle(ErrorBlock_PrintNoJobSelected);

    CoreJobWS *job_ws = ws.currentws;
    MyError err = checkpersistenterror(ws);
    if (err)
        return err;

    if (job_ws->copiestodo != 0u) {
        err = ws.messages.lookupSingle(ErrorBlock_PrintPrintingPage);
    }

    if (!err && (regs->r[0] & 0xFE000000u) != 0u) {
        err = ws.messages.lookupSingle(ErrorBlock_PrintInvalidCopies);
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
            err = ws.messages.lookupSingle(ErrorBlock_PrintNotOnePage);
        }
    }

    {
        MyError escape_err = enableescapes(ws);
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

static MyError PDriver_GetRectangle(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    if (ws.currenthandle == 0u)
        return ws.messages.lookupSingle(ErrorBlock_PrintNoJobSelected);

    CoreJobWS *job_ws = ws.currentws;
    MyError err = checkpersistenterror(ws);
    if (err)
        return err;

    if (job_ws->copiestodo == 0u) {
        err = ws.messages.lookupSingle(ErrorBlock_PrintNoCurrentPage);
    }

    if (!err) {
        err = vdu5_flush(ws);
    }

    {
        MyError escape_err = enableescapes(ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }

    if (!err) {
        regs->r[0] = job_ws->copiestodo;
    }
    return getrectangle_shared(ws, job_ws, regs, err);
}

static MyError PDriver_CancelJob(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    uint32_t handle = regs->r[0];
    CoreJobWS *job_ws = nullptr;
    CoreJobWS **link_ptr = nullptr;

    if (!findjob(ws, handle, &job_ws, &link_ptr)) {
        return ws.messages.lookupSingle(ErrorBlock_PrintNoSuchJob);
    }

    MyError err = ws.messages.lookupSingle(ErrorBlock_PrintCancelled);
    CoreJobWS *saved_ws = ws.currentws;
    ws.currentws = job_ws;
    (void)makepersistentnosuffix(ws, err);
    ws.currentws = saved_ws;

    return nullptr;
}

static MyError PDriver_EnumerateJobs(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    uint32_t prev = regs->r[0];
    CoreJobWS *job_ws = nullptr;
    CoreJobWS **link_ptr = nullptr;

    if (prev == 0u) {
        job_ws = ws.printjoblist;
    } else if (!findjob(ws, prev, &job_ws, &link_ptr)) {
        return ws.messages.lookupSingle(ErrorBlock_PrintNoSuchJob);
    } else {
        job_ws = job_ws ? job_ws->joblink : nullptr;
    }

    regs->r[0] = job_ws ? job_ws->jobhandle : 0u;
    return nullptr;
}

static MyError PDriver_CancelJobWithError(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    uint32_t handle = regs->r[0];
    CoreJobWS *job_ws = nullptr;
    CoreJobWS **link_ptr = nullptr;

    if (!findjob(ws, handle, &job_ws, &link_ptr)) {
        return ws.messages.lookupSingle(ErrorBlock_PrintNoSuchJob);
    }

    MyError err = (MyError )(uintptr_t)regs->r[1];
    CoreJobWS *saved_ws = ws.currentws;
    ws.currentws = job_ws;
    (void)makepersistentnosuffix(ws, err);
    ws.currentws = saved_ws;
    return nullptr;
}

static MyError PDriver_DeclareFont(_kernel_swi_regs *regs, void *pw) {
    CoreWS& ws = coreWs(pw);

    if (ws.currenthandle == 0u) {
        return ws.messages.lookupSingle(ErrorBlock_PrintNoJobSelected);
    }

    CoreJobWS *job_ws = ws.currentws;
    MyError err = checkpersistenterror(ws);
    if (err)
        return err;

    if (job_ws->copiestodo != 0u)
        return ws.messages.lookupSingle(ErrorBlock_PrintNoCurrentPage);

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
    return PDriver_CheckFeatures(regs, pw).toKernelOSError();
}

_kernel_oserror* PDriver_PageSize_Handler(int number,
                                          _kernel_swi_regs* regs,
                                          void* pw)
{
    (void)number;
    return PDriver_PageSize(regs, pw).toKernelOSError();
}

_kernel_oserror* PDriver_SetPageSize_Handler(int number,
                                             _kernel_swi_regs* regs,
                                             void* pw)
{
    (void)number;
    return PDriver_SetPageSize(regs, pw).toKernelOSError();
}

_kernel_oserror* PDriver_CreateJob_Handler(int number,
                                           _kernel_swi_regs* regs,
                                           void* pw)
{
    if (number == PDriverHandler_SelectIllustration)
        return PDriver_SelectIllustration(regs, pw).toKernelOSError();

    return PDriver_SelectJob(regs, pw).toKernelOSError();
}

_kernel_oserror* PDriver_EndJob_Handler(int number,
                                        _kernel_swi_regs* regs,
                                        void* pw)
{
    (void)number;
    return PDriver_EndJob(regs, pw).toKernelOSError();
}

_kernel_oserror* PDriver_AbortJob_Handler(int number,
                                          _kernel_swi_regs* regs,
                                          void* pw)
{
    (void)number;
    return PDriver_AbortJob(regs, pw).toKernelOSError();
}

_kernel_oserror* PDriver_Reset_Handler(int number,
                                       _kernel_swi_regs* regs,
                                       void* pw)
{
    (void)number;
    return PDriver_Reset(regs, pw).toKernelOSError();
}

_kernel_oserror* PDriver_GiveRectangle_Handler(int number,
                                               _kernel_swi_regs* regs,
                                               void* pw)
{
    (void)number;
    return PDriver_GiveRectangle(regs, pw).toKernelOSError();
}

_kernel_oserror* PDriver_DrawPage_Handler(int number,
                                          _kernel_swi_regs* regs,
                                          void* pw)
{
    (void)number;
    return PDriver_DrawPage(regs, pw).toKernelOSError();
}

_kernel_oserror* PDriver_GetRectangle_Handler(int number,
                                              _kernel_swi_regs* regs,
                                              void* pw)
{
    (void)number;
    return PDriver_GetRectangle(regs, pw).toKernelOSError();
}

_kernel_oserror* PDriver_CancelJob_Handler(int number,
                                           _kernel_swi_regs* regs,
                                           void* pw)
{
    if (number == PDriverHandler_CancelJobWithError)
        return PDriver_CancelJobWithError(regs, pw).toKernelOSError();

    return PDriver_CancelJob(regs, pw).toKernelOSError();
}

_kernel_oserror* PDriver_DeclareFont_Handler(int number,
                                             _kernel_swi_regs* regs,
                                             void* pw)
{
    (void)number;
    return PDriver_DeclareFont(regs, pw).toKernelOSError();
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
        return miscop_decode(reason, regs, ws).toKernelOSError();

    MyError err;

    switch (reason) {
    case PDriverMiscOp_AddFont:
        err = miscop_addfont(*regs, ws);
        break;

    case PDriverMiscOp_RemoveFonts:
        err = miscop_removefonts(ws);
        break;

    case PDriverMiscOp_ListFonts:
        err = miscop_enumfonts(*regs, ws);
        break;

    default:
        err = ws.messages.lookupSingle(ErrorBlock_PrintBadMiscOp);
        break;
    }

    return err.toKernelOSError();
}
