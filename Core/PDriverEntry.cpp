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

#include <stdio.h>

#ifndef PDRIVER_DEBUG_LOG
#define PDRIVER_DEBUG_LOG 1
#endif

enum PDriverMiscOp {
    PDriverMiscOp_AddFont       = 0,
    PDriverMiscOp_RemoveFonts   = 1,
    PDriverMiscOp_ListFonts     = 2
};

static FontBlockList& miscop_fontList(CoreWS& ws);

static void debugLog(const char* text)
{
#if PDRIVER_DEBUG_LOG
    FILE* f = fopen("DEBUG", "a");
    if (f == nullptr)
        return;

    fprintf(f, "%s\n", text);
    fflush(f);
#else
    (void)text;
#endif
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

_kernel_oserror* PDriver_Info_Handler(int number, _kernel_swi_regs *regs, void *pw)
{
    debugLog("info");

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
    debugLog("setInfo");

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
    debugLog("selectIllustration");

    FileHandle handle(regs->r[0]);
    const char* title = (const char*)regs->r[1];
    FileHandle previous;
    MyError err = PDriver::selectIllustration(handle, title, previous);
    if (err)
        return err.toKernelOSError();

    regs->r[0] = previous;

CoreWS& ws = CoreWS::instance();
return ws.messages.lookupError(ErrorBlock_PrintBadMiscOp).toKernelOSError();

    return nullptr;
}

_kernel_oserror* PDriver_CurrentJob_Handler(int number,
                                            _kernel_swi_regs *regs,
                                            void *pw)
{
    regs->r[0] = (uintptr_t)PDriver::currentJob();

    return nullptr;
}

_kernel_oserror* PDriver_EnumerateJobs_Handler(int number,
                                               _kernel_swi_regs *regs,
                                               void *pw)
{
CoreWS& ws = CoreWS::instance();
return ws.messages.lookupError(ErrorBlock_PrintBadMiscOp).toKernelOSError();

    FileHandle jobHandle(regs->r[0]);
    CoreJobWS* nextJob;

    MyError err = PDriver::enumerateJobs(jobHandle, nextJob).toKernelOSError();
    if (err)
        return err.toKernelOSError();

    regs->r[0] = nextJob != nullptr ? nextJob->jobhandle : 0;

    return nullptr;
}



static MyError PDriver_DeclareFont(OS::Regs& regs, void *pw) {
    CoreWS& ws = CoreWS::instance();

    if (ws.currentJob() == nullptr)
        return ws.messages.lookupError(ErrorBlock_PrintNoJobSelected);

    CoreJobWS *job_ws = ws.currentJob();
    MyError err = job_ws->checkPersistentError();
    if (err)
        return err;

    if (job_ws->copiestodo != 0u)
        return ws.messages.lookupError(ErrorBlock_PrintNoCurrentPage);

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
    CoreWS& ws = CoreWS::instance();
    static _kernel_oserror e = { 5, "Potato" };
    return &e;
return ws.messages.lookupError(ErrorBlock_PrintBadHalftone).toKernelOSError();
    debugLog("selectjob");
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
    CoreWS& ws = CoreWS::instance();
return ws.messages.lookupError(ErrorBlock_PrintBadMiscOp).toKernelOSError();
    return PDriver::endJob(FileHandle(regs->r[0])).toKernelOSError();
}

_kernel_oserror* PDriver_AbortJob_Handler(int number,
                                          _kernel_swi_regs* regs,
                                          void* pw)
{
    CoreWS& ws = CoreWS::instance();
return ws.messages.lookupError(ErrorBlock_PrintBadMiscOp).toKernelOSError();
    return PDriver::abortJob(FileHandle(regs->r[0])).toKernelOSError();
}

_kernel_oserror* PDriver_Reset_Handler(int number,
                                       _kernel_swi_regs* regs,
                                       void* pw)
{
    CoreWS& ws = CoreWS::instance();
return ws.messages.lookupError(ErrorBlock_PrintBadMiscOp).toKernelOSError();

    return PDriver::reset().toKernelOSError();
}

_kernel_oserror* PDriver_GiveRectangle_Handler(int number,
                                               _kernel_swi_regs* regs,
                                               void* pw)
{
    CoreWS& ws = CoreWS::instance();
return ws.messages.lookupError(ErrorBlock_PrintBadMiscOp).toKernelOSError();
    debugLog("giverectangle");
    uint32_t id = regs->r[0];
    const Rect<OS::Unit>* box = (const Rect<OS::Unit>*)regs->r[1];
    const Draw::DimensionlessTransform* transform = (const Draw::DimensionlessTransform*)regs->r[2];
    const Point<OS::Millipoint>* bottomLeft = (const Point<OS::Millipoint>*)regs->r[4];
    const uint32_t bgColour = regs->r[4];

    // FIXME: Check for null and error?

    return PDriver::giveRectangle(id, *box, *transform, *bottomLeft, bgColour).toKernelOSError();
}

_kernel_oserror* PDriver_DrawPage_Handler(int number,
                                          _kernel_swi_regs* regs,
                                          void* pw)
{
    CoreWS& ws = CoreWS::instance();
    debugLog("drawpage");

return ws.messages.lookupError(ErrorBlock_PrintBadMiscOp).toKernelOSError();
    return PDriver::drawPage(OS::Regs(regs)).toKernelOSError();
}

_kernel_oserror* PDriver_GetRectangle_Handler(int number,
                                              _kernel_swi_regs* regs,
                                              void* pw)
{
    CoreWS& ws = CoreWS::instance();
return ws.messages.lookupError(ErrorBlock_PrintBadMiscOp).toKernelOSError();
// FIXME: DISABLED
return nullptr;
    return PDriver::getRectangle(OS::Regs(regs)).toKernelOSError();
}

_kernel_oserror* PDriver_CancelJob_Handler(int number,
                                           _kernel_swi_regs* regs,
                                           void* pw)
{
    CoreWS& ws = CoreWS::instance();
return ws.messages.lookupError(ErrorBlock_PrintBadMiscOp).toKernelOSError();

    return PDriver::cancelJob(OS::Regs(regs)).toKernelOSError();
}

_kernel_oserror* PDriver_ScreenDump_Handler(int number,
                                            _kernel_swi_regs* regs,
                                            void* pw)
{
    return PDriver::screenDump(OS::Regs(regs)).toKernelOSError();
}

_kernel_oserror* PDriver_DeclareFont_Handler(int number,
                                             _kernel_swi_regs* regs,
                                             void* pw)
{
    CoreWS& ws = CoreWS::instance();
return ws.messages.lookupError(ErrorBlock_PrintBadMiscOp).toKernelOSError();
// FIXME: DISABLED
return nullptr;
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
    debugLog("setprinter");
    (void)number;
    (void)regs;
    return configure_setprinter(CoreWS::instance()).toKernelOSError();
}

_kernel_oserror* PDriver_CancelJobWithError_Handler(int number,
                                                    _kernel_swi_regs *regs,
                                                    void *pw)
{
CoreWS& ws = CoreWS::instance();
return ws.messages.lookupError(ErrorBlock_PrintBadMiscOp).toKernelOSError();

    FileHandle toCancel = regs->r[0];
    MyError withError = (_kernel_oserror*)regs->r[1];
    return PDriver::cancelJobWithError(toCancel, withError).toKernelOSError();
}

_kernel_oserror* PDriver_InsertIllustration_Handler(int number,
                                                    _kernel_swi_regs* regs,
                                                    void* pw)
{
    CoreWS& ws = CoreWS::instance();
return ws.messages.lookupError(ErrorBlock_PrintBadMiscOp).toKernelOSError();

    FileHandle handle = regs->r[0];
    const Draw::Path* clipPath = (const Draw::Path*)regs->r[1];
    const Point<OS::Unit> bottomLeft = Point<OS::Unit>(regs->r[2], regs->r[3]);
    const Point<OS::Unit> bottomRight = Point<OS::Unit>(regs->r[4], regs->r[5]);
    const Point<OS::Unit> topLeft = Point<OS::Unit>(regs->r[6], regs->r[7]);

    return PDriver::insertIllustration(handle, clipPath,
                                       bottomLeft, bottomRight, topLeft).toKernelOSError();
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

    return PDriver::setDriver(args).toKernelOSError();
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

// FIXME: DISABLED
return ws.messages.lookupError(ErrorBlock_PrintBadMiscOp).toKernelOSError();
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
        err = ws.messages.lookupError(ErrorBlock_PrintBadMiscOp);
        break;
    }

    return err.toKernelOSError();
}
