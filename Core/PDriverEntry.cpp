#include "cmhg.h"

#include "PDriver.h"

#include "Colour.h"
#include "Constants.h"
#include "CtrlString.h"
#include "Device.h"
#include "Intercept.h"
#include "Job.h"
#include "JobManager.h"
#include "MsgCode.h"
#include "OS.h"
#include "PDriver.h"
#include "UserRectangle.h"
#include "VDU5.h"
#include "Workspace.h"
#include "Wrch.h"

#include "RLib/OS/Error.h"

#include <stddef.h>
#include <string.h>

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

static MyError miscop_addfont(const OS::Regs& regs, CoreWS& ws)
{
    FontBlockAddRequest request;
    request.riscosName = CtrlString((const char *)(uintptr_t)regs[1]);
    request.alienName = CtrlString((const char *)(uintptr_t)regs[2]);
    request.word = FontBlockWord(regs[3]);
    request.addFlags = FontBlockAddFlag(regs[4]);

    return miscop_fontList(ws).addFont(ws, request);
}

static MyError miscop_removefonts(CoreWS& ws)
{
    miscop_fontList(ws).empty();
    return nullptr;
}

static MyError miscop_enumfonts(OS::Regs& regs, CoreWS& ws)
{
    FontBlockEnumeration enumeration;
    enumeration.buffer = (FontBlockEnumerationRecord*)(uintptr_t)regs[1];
    enumeration.remainingSize = regs[2];
    enumeration.handle = regs[3];

    miscop_fontList(ws).enumerate(enumeration);

    regs[1] = (uint32_t)(uintptr_t)enumeration.buffer;
    regs[2] = enumeration.remainingSize;
    regs[3] = enumeration.handle;
    return nullptr;
}

static MyError getrectangle_shared(CoreWS& ws,
                                   CoreJobWS *core_job_ws,
                                   OS::Regs& regs,
                                   MyError err)
{
    uint32_t copies = regs[0];
    uint32_t rectId = 0;

    Geometry::Rect<OS::Unit> box;

    if (!err)
        err = pagebox_nextbox(copies, rectId, box, ws);

    MyError escape_err = ws.m_escapeState.disableAndCheck();
    if (escape_err)
        err = escape_err;

    if (err)
        return core_job_ws->makePersistentError(err, ws);

    if (copies == 0) {
        core_job_ws->clearRectangles();

        core_job_ws->disabled = Disabled_NoPage;
        core_job_ws->copiestodo = 0;
        regs[0] = 0;

        return nullptr;
    }

    if (!ws.m_countingPass) {
        int32_t *out = (int32_t *)(uintptr_t)regs[1];
        if (out) {
            out[0] = box.x0.raw();
            out[1] = box.y0.raw();
            out[2] = box.x1.raw();
            out[3] = box.y1.raw();
        }
        core_job_ws->disabled = Disabled(0);
        core_job_ws->copiestodo = (uint32_t)copies;
        regs[0] = copies | (1u<<24);
        regs[2] = rectId;
        return nullptr;
    }

    Offset<OS::Unit> offset = core_job_ws->usersoffset;
    box.offsetBy(offset);

    int32_t *out = (int32_t *)(uintptr_t)regs[1];
    if (out) {
        out[0] = box.x0.raw();
        out[1] = box.y0.raw();
        out[2] = box.x1.raw();
        out[3] = box.y1.raw();
    }

    err = wrch_defaultbox(ws);
    if (!err) {
        defaultdotpattern(core_job_ws);
        core_job_ws->currentsprite = Sprite::Selector(Sprite::AreaValue(-1), nullptr, Sprite::Id());
        err = pagebox_cleartobg(ws);
    }
    if (!err) {
        core_job_ws->screenVars.bgmode = OS::GCOLAction(0);
        uint32_t gcol = (uint32_t)core_job_ws->screenVars.bggcol;
        gcol = (gcol & 0x00FFFFFFu) | 0x80000000u;
        core_job_ws->screenVars.bggcol = (int32_t)gcol;
        core_job_ws->screenVars.bgrgb = (int32_t)core_job_ws->usersbg;

        err = core_job_ws->vdu5().init(core_job_ws->m_cursorControl, ws);
    }

    if (err) {
        return core_job_ws->makePersistentError(err, ws);
    }

    core_job_ws->disabled = Disabled(0);
    core_job_ws->copiestodo = (uint32_t)copies;
    regs[0] = (uint32_t)copies;
    regs[2] = rectId;
    return nullptr;
}


_kernel_oserror* PDriver_Info_Handler(int number, _kernel_swi_regs *regs, void *pw)
{
    uint32_t version;
    const PDriverInfo& info = PDriver::info(version);

    regs->r[0] = version;
    regs->r[1] = info.pixelResX();
    regs->r[2] = info.pixelResY();
    regs->r[3] = info.features();
    regs->r[4] = (uintptr_t)info.printerName();
    regs->r[5] = info.htoneResX();
    regs->r[6] = info.htoneResY();
    regs->r[7] = info.printer();

    return nullptr;
}

_kernel_oserror* PDriver_SetInfo_Handler(int number, _kernel_swi_regs *regs, void *pw)
{
    uint32_t pixelResX(regs->r[1]);
    uint32_t pixelResY(regs->r[2]);
    PDriverInfo::Features features = (PDriverInfo::Features)regs->r[3];
    const char* printerName((const char *)(uintptr_t)regs->r[4]);
    uint32_t htoneResX = regs->r[5];
    uint32_t htoneResY = regs->r[6];
    uint32_t printer = regs->r[7];

    SetPDriverInfo info(pixelResX, pixelResY, features, printerName,
                        htoneResX, htoneResY, printer);

    return PDriver::setInfo(info).toKernelOSError();
}


_kernel_oserror* PDriver_SelectIllustration_Handler(int number,
                                                    _kernel_swi_regs *regs,
                                                    void *pw)
{
    (void)number;
    CoreWS& ws = CoreWS::instance();
    FileHandle previous = 0;
    MyError err = ws.jobMgr().selectJob((FileHandle)regs->r[0],
                                        (const char*)(uintptr_t)regs->r[1],
                                        true,
                                        previous);
    if (err == nullptr)
        regs->r[0] = previous;

    return err.toKernelOSError();
}

_kernel_oserror* PDriver_CurrentJob_Handler(int number,
                                            _kernel_swi_regs *regs,
                                            void *pw)
{
    regs->r[0] = (uintptr_t)PDriver::currentJob();

    return nullptr;
}

static MyError PDriver_Reset(OS::Regs& regs, void *pw)
{
    (void)regs;

    CoreWS& ws = CoreWS::instance();

}

static MyError PDriver_GiveRectangle(OS::Regs& regs, void *pw) {
    CoreWS& ws = CoreWS::instance();
    MyError err = nullptr;

    if (ws.currentJob() == nullptr)
        return ws.messages.lookupSingle(ErrorBlock_PrintNoJobSelected);

    CoreJobWS *job_ws = ws.currentJob();
    if ((err = job_ws->checkPersistentError()) != nullptr)
        return err;

    if (job_ws->copiestodo != 0) {
        err = ws.messages.lookupSingle(ErrorBlock_PrintPrintingPage);
        err = job_ws->makePersistentError(err, ws);
        return err;
    }

    void *block;
    if ((err = rma_claim(sizeof(UserRectangle), block)) != nullptr)
        return job_ws->makePersistentError(err, ws);

    UserRectangle *rect = (UserRectangle *)block;

    job_ws->rectlist.addTail(rect);

    rect->rectangleid = regs[0];
    rect->rectanglebg = regs[4];

    const Rect<OS::Unit>* box = (const Rect<OS::Unit>*)(uintptr_t)regs[1];

    rect->rectoffset.dx = box->x0;
    rect->rectoffset.dy = box->y0;
    rect->rectbox.width = box->width();
    rect->rectbox.height = box->height();

    const Base::Fixed<16>* transform = (const Base::Fixed<16> *)(uintptr_t)regs[2];
    memcpy(&rect->recttransform, transform, sizeof(rect->recttransform));

    const Point<OS::Millipoint> *bottomleft = (const Point<OS::Millipoint> *)(uintptr_t)regs[3];
    rect->rectbottomleft = *bottomleft;

    return nullptr;
}

static MyError PDriver_DrawPage(OS::Regs& regs, void *pw) {
    CoreWS& ws = CoreWS::instance();

    if (ws.currentJob() == nullptr)
        return ws.messages.lookupSingle(ErrorBlock_PrintNoJobSelected);

    CoreJobWS *job_ws = ws.currentJob();
    MyError err = job_ws->checkPersistentError();
    if (err)
        return err;

    if (job_ws->copiestodo != 0u)
        err = ws.messages.lookupSingle(ErrorBlock_PrintPrintingPage);

    if (!err && (regs[0] & 0xfe000000u) != 0)
        err = ws.messages.lookupSingle(ErrorBlock_PrintInvalidCopies);

    if (!err) {
        uint32_t flags = regs[0] & 0xFF000000u;
        regs[0] -= flags;
        ws.m_countingPass = (flags & 0x01000000u) ? true : false;
    }

    if (!err) {
        uint32_t pages = job_ws->numberofpages + 1u;
        job_ws->numberofpages = pages;
        if (pages != 1u && job_ws->illustrationjob != 0u) {
            err = ws.messages.lookupSingle(ErrorBlock_PrintNotOnePage);
        }
    }

    {
        MyError escape_err = ws.m_escapeState.enable();
        if (!err && escape_err) {
            err = escape_err;
        }
    }

    if (!err) {
        err = pagebox_setup((int32_t)regs[0],
                            (int32_t)regs[2],
                            (const char *)(uintptr_t)regs[3],
                            ws);
    }

    return getrectangle_shared(ws, job_ws, regs, err);
}

static MyError PDriver_GetRectangle(OS::Regs& regs, void *pw) {
    CoreWS& ws = CoreWS::instance();

    if (ws.currentJob() == nullptr)
        return ws.messages.lookupSingle(ErrorBlock_PrintNoJobSelected);

    CoreJobWS *job_ws = ws.currentJob();
    MyError err = job_ws->checkPersistentError();
    if (err)
        return err;

    if (job_ws->copiestodo == 0u) {
        err = ws.messages.lookupSingle(ErrorBlock_PrintNoCurrentPage);
    }

    if (!err) {
        err = vdu5_flush(ws);
    }

    {
        MyError escape_err = ws.m_escapeState.enable();
        if (!err && escape_err) {
            err = escape_err;
        }
    }

    if (!err) {
        regs[0] = job_ws->copiestodo;
    }
    return getrectangle_shared(ws, job_ws, regs, err);
}

static MyError PDriver_CancelJob(OS::Regs& regs, void *pw) {
    CoreWS& ws = CoreWS::instance();

    uint32_t handle = regs[0];
    CoreJobWS *job_ws = nullptr;
    CoreJobWS **link_ptr = nullptr;

    job_ws = ws.jobMgr().findJob((FileHandle)handle, &link_ptr);
    if (job_ws == nullptr) {
        return ws.messages.lookupSingle(ErrorBlock_PrintNoSuchJob);
    }

    MyError err = ws.messages.lookupSingle(ErrorBlock_PrintCancelled);
    (void)job_ws->makePersistentNoSuffix(err);

    return nullptr;
}

static MyError PDriver_EnumerateJobs(OS::Regs& regs, CoreWS& ws)
{
    uint32_t prev = regs[0];
    CoreJobWS *job_ws = nullptr;
    CoreJobWS **link_ptr = nullptr;

    if (prev == 0) {
        job_ws = ws.jobMgr().list();
    } else if ((job_ws = ws.jobMgr().findJob((FileHandle)prev, &link_ptr)) == nullptr) {
        return ws.messages.lookupSingle(ErrorBlock_PrintNoSuchJob);
    } else {
        job_ws = job_ws ? job_ws->joblink : nullptr;
    }

    regs[0] = job_ws ? job_ws->jobhandle : 0u;
    return nullptr;
}

_kernel_oserror* PDriver_EnumerateJobs_Handler(int number,
                                               _kernel_swi_regs *regs,
                                               void *pw)
{
    (void)number;
    CoreWS& ws = CoreWS::instance();
    return PDriver_EnumerateJobs(OS::Regs(regs), ws).toKernelOSError();
}


static MyError PDriver_CancelJobWithError(OS::Regs& regs, CoreWS& ws) {
    uint32_t handle = regs[0];
    CoreJobWS *job_ws = nullptr;
    CoreJobWS **link_ptr = nullptr;

    job_ws = ws.jobMgr().findJob((FileHandle)handle, &link_ptr);
    if (job_ws == nullptr) {
        return ws.messages.lookupSingle(ErrorBlock_PrintNoSuchJob);
    }

    MyError err = (MyError)(uintptr_t)regs[1];
    (void)job_ws->makePersistentNoSuffix(err);
    return nullptr;
}

static MyError PDriver_DeclareFont(OS::Regs& regs, void *pw) {
    CoreWS& ws = CoreWS::instance();

    if (ws.currentJob() == nullptr)
        return ws.messages.lookupSingle(ErrorBlock_PrintNoJobSelected);

    CoreJobWS *job_ws = ws.currentJob();
    MyError err = job_ws->checkPersistentError();
    if (err)
        return err;

    if (job_ws->copiestodo != 0u)
        return ws.messages.lookupSingle(ErrorBlock_PrintNoCurrentPage);

    uint32_t handle = regs[0];
    uint32_t flags = regs[2];

    const char *name_ptr = (const char *)(uintptr_t)regs[1];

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
    return PDriver::checkFeatures(OS::Regs(regs)).toKernelOSError();
}

_kernel_oserror* PDriver_PageSize_Handler(int number,
                                          _kernel_swi_regs* regs,
                                          void* pw)
{
    const PDriverPageSize& pageSize = PDriver::pageSize();

    regs->r[1] = pageSize.size.width.raw();
    regs->r[2] = pageSize.size.height.raw();
    regs->r[3] = pageSize.rect.x0.raw();
    regs->r[4] = pageSize.rect.y0.raw();
    regs->r[5] = pageSize.rect.x1.raw();
    regs->r[6] = pageSize.rect.y1.raw();

    return nullptr;
}

_kernel_oserror* PDriver_SetPageSize_Handler(int number,
                                             _kernel_swi_regs* regs,
                                             void* pw)
{
    PDriverPageSize pageSize;

    pageSize.size.width = regs->r[1];
    pageSize.size.height = regs->r[2];
    pageSize.rect.x0 = regs->r[3];
    pageSize.rect.y0 = regs->r[4];
    pageSize.rect.x1 = regs->r[5];
    pageSize.rect.y1 = regs->r[6];

    PDriver::setPageSize(pageSize);

    return nullptr;
}

_kernel_oserror* PDriver_SelectJob_Handler(int number,
                                           _kernel_swi_regs* regs,
                                           void* pw)
{
    FileHandle fileHandle = FileHandle(regs->r[0]);
    const char* title = (const char*)regs->r[1];
    FileHandle previousHandle;

    MyError err = PDriver::selectJob(fileHandle, title, previousHandle);
    if (err)
        return err.toKernelOSError();

    regs->r[0] = previousHandle;

    return nullptr;
}

_kernel_oserror* PDriver_EndJob_Handler(int number,
                                        _kernel_swi_regs* regs,
                                        void* pw)
{
    return PDriver::endJob(FileHandle(regs->r[0])).toKernelOSError();
}

_kernel_oserror* PDriver_AbortJob_Handler(int number,
                                          _kernel_swi_regs* regs,
                                          void* pw)
{
    return PDriver::abortJob(FileHandle(regs->r[0])).toKernelOSError();
}

_kernel_oserror* PDriver_Reset_Handler(int number,
                                       _kernel_swi_regs* regs,
                                       void* pw)
{
    (void)number;
    return PDriver_Reset(OS::Regs(regs), pw).toKernelOSError();
}

_kernel_oserror* PDriver_GiveRectangle_Handler(int number,
                                               _kernel_swi_regs* regs,
                                               void* pw)
{
    (void)number;
    return PDriver_GiveRectangle(OS::Regs(regs), pw).toKernelOSError();
}

_kernel_oserror* PDriver_DrawPage_Handler(int number,
                                          _kernel_swi_regs* regs,
                                          void* pw)
{
    (void)number;
    return PDriver_DrawPage(OS::Regs(regs), pw).toKernelOSError();
}

_kernel_oserror* PDriver_GetRectangle_Handler(int number,
                                              _kernel_swi_regs* regs,
                                              void* pw)
{
    (void)number;
    return PDriver_GetRectangle(OS::Regs(regs), pw).toKernelOSError();
}

_kernel_oserror* PDriver_CancelJob_Handler(int number,
                                           _kernel_swi_regs* regs,
                                           void* pw)
{
    (void)number;
    return PDriver_CancelJob(OS::Regs(regs), pw).toKernelOSError();
}

_kernel_oserror* PDriver_ScreenDump_Handler(int number,
                                            _kernel_swi_regs* regs,
                                            void* pw)
{
    (void)number;
    (void)pw;
    return screendump_dump((int32_t)regs->r[0]).toKernelOSError();
}

_kernel_oserror* PDriver_DeclareFont_Handler(int number,
                                             _kernel_swi_regs* regs,
                                             void* pw)
{
    (void)number;
    return PDriver_DeclareFont(OS::Regs(regs), pw).toKernelOSError();
}

static FontBlockList& miscop_fontList(CoreWS& ws)
{
    if (ws.currentJob() != nullptr)
        return ws.currentJob()->jobfontlist;

    return ws.fontlist;
}

_kernel_oserror* PDriver_SetPrinter_Handler(int number,
                                            _kernel_swi_regs* regs,
                                            void* pw)
{
    (void)number;
    (void)regs;
    return configure_setprinter(CoreWS::instance()).toKernelOSError();
}

_kernel_oserror* PDriver_CancelJobWithError_Handler(int number,
                                                    _kernel_swi_regs *regs,
                                                    void *pw)
{
    (void)number;
    CoreWS& ws = CoreWS::instance();
    return PDriver_CancelJobWithError(OS::Regs(regs), ws).toKernelOSError();
}

_kernel_oserror* PDriver_InsertIllustration_Handler(int number,
                                                    _kernel_swi_regs* regs,
                                                    void* pw)
{
    (void)number;
    return picture_insert((int32_t)regs->r[0],
                          (const uint8_t *)(uintptr_t)regs->r[1],
                          (int32_t)regs->r[2],
                          (int32_t)regs->r[3],
                          (int32_t)regs->r[4],
                          (int32_t)regs->r[5],
                          (int32_t)regs->r[6],
                          (int32_t)regs->r[7],
                          CoreWS::instance()).toKernelOSError();
}

_kernel_oserror* PDriver_SetDriver_Handler(int number,
                                           _kernel_swi_regs* regs,
                                           void* pw)
{
    (void)number;

    CoreSetDriverArgs args;
    args.r1 = regs->r[1];
    args.r2 = regs->r[2];
    args.r3 = regs->r[3];
    args.r4 = regs->r[4];
    args.r5 = regs->r[5];
    return configure_setdriver(&args, CoreWS::instance()).toKernelOSError();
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
    CoreWS& ws = CoreWS::instance();

    uint32_t reason = regs->r[0];

    // If bit 31 set then pass to device specific code
    if ((reason & TopBit) != 0u)
        return miscop_decode(reason, regs, ws).toKernelOSError();

    MyError err;

    switch (reason) {
    case PDriverMiscOp_AddFont:
        err = miscop_addfont(OS::Regs(regs), ws);
        break;

    case PDriverMiscOp_RemoveFonts:
        err = miscop_removefonts(ws);
        break;

    case PDriverMiscOp_ListFonts:
        err = miscop_enumfonts(OS::Regs(regs), ws);
        break;

    default:
        err = ws.messages.lookupSingle(ErrorBlock_PrintBadMiscOp);
        break;
    }

    return err.toKernelOSError();
}
