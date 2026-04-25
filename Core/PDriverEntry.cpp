#include "cmhg.h"

#include "PDriver.h"

#include "Colour.h"
#include "Constants.h"
#include "CtrlString.h"
#include "Device.h"
#include "InterceptManager.h"
#include "InterceptWrch.h"
#include "Job.h"
#include "JobManager.h"
#include "MsgCode.h"
#include "OS.h"
#include "PDriver.h"
#include "UserRectangle.h"
#include "VDU5.h"
#include "Workspace.h"

#include "RLib/OS/Error.h"

#include <stddef.h>
#include <string.h>

#include <stdio.h>

enum PDriverMiscOp {
    PDriverMiscOp_AddFont       = 0,
    PDriverMiscOp_RemoveFonts   = 1,
    PDriverMiscOp_ListFonts     = 2
};

static FontBlockList& miscop_fontList(CoreWS& ws);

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

static MyError miscop_enumfonts(OS::Regs regs, CoreWS& ws)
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
    regs->r[4] = (uint32_t)(uintptr_t)info.printerName();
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
    debugLog("selectIllustration  file:%u", regs->r[0]);

    FileHandle handle(regs->r[0]);
    const char* title = (const char*)regs->r[1];
    FileHandle previous;
    MyError err = PDriver::selectIllustration(handle, title, previous);
        debugLog("selectIllustration returned");

    if (err)
        return err.toKernelOSError();

    regs->r[0] = previous;
    debugLog("selectIllustration finishing previous:%u", regs->r[0]);

    return nullptr;
}

_kernel_oserror* PDriver_CurrentJob_Handler(int number,
                                            _kernel_swi_regs *regs,
                                            void *pw)
{
    debugLog("currentjob");
    regs->r[0] = (uintptr_t)PDriver::currentJob();

    return nullptr;
}

_kernel_oserror* PDriver_EnumerateJobs_Handler(int number,
                                               _kernel_swi_regs *regs,
                                               void *pw)
{
    debugLog("enumeratejobs from:%u", regs->r[0]);
CoreWS& ws = CoreWS::instance();
return ws.messages.lookupError(ErrorBlock_PrintNotOnePage).toKernelOSError();

    FileHandle jobHandle(regs->r[0]);
    CoreJobWS* nextJob;

    MyError err = PDriver::enumerateJobs(jobHandle, nextJob).toKernelOSError();
    if (err)
        return err.toKernelOSError();

    regs->r[0] = nextJob != nullptr ? nextJob->jobhandle : 0;

    return nullptr;
}

_kernel_oserror* PDriver_CheckFeatures_Handler(int number,
                                               _kernel_swi_regs* regs,
                                               void* pw)
{
    debugLog("checkfeatures r0:%u r1:%u", regs->r[0], regs->r[1]);
    return PDriver::checkFeatures(OS::Regs(regs)).toKernelOSError();
}

_kernel_oserror* PDriver_PageSize_Handler(int number,
                                          _kernel_swi_regs* regs,
                                          void* pw)
{
    debugLog("pagesize");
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
    debugLog("setpagesize %d,%d", regs->r[1], regs->r[2]);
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
    debugLog("selectjob  file:%u", regs->r[0]);
    FileHandle fileHandle = FileHandle(regs->r[0]);
    const char* title = (const char*)regs->r[1];
    FileHandle previousHandle;

    MyError err = PDriver::selectJob(fileHandle, title, previousHandle);
    if (err)
        return err.toKernelOSError();

    regs->r[0] = previousHandle;
    debugLog("selectjob return previous:%u", regs->r[0]);

    return nullptr;
}

_kernel_oserror* PDriver_EndJob_Handler(int number,
                                        _kernel_swi_regs* regs,
                                        void* pw)
{
    debugLog("endjob %u", regs->r[0]);
    
    _kernel_oserror* e = PDriver::endJob(FileHandle(regs->r[0])).toKernelOSError();

    debugLog("    endjob returning %p", e);

    return e;
}

_kernel_oserror* PDriver_AbortJob_Handler(int number,
                                          _kernel_swi_regs* regs,
                                          void* pw)
{
    debugLog("abortjob %u", regs->r[0]);
    _kernel_oserror* e = PDriver::abortJob(FileHandle(regs->r[0])).toKernelOSError();

        debugLog("abortjob returning %p", e);
return e;
}

_kernel_oserror* PDriver_Reset_Handler(int number,
                                       _kernel_swi_regs* regs,
                                       void* pw)
{
    debugLog("reset");
    CoreWS& ws = CoreWS::instance();
return ws.messages.lookupError(ErrorBlock_PrintNoColour).toKernelOSError();

    return PDriver::reset().toKernelOSError();
}

_kernel_oserror* PDriver_GiveRectangle_Handler(int number,
                                               _kernel_swi_regs* regs,
                                               void* pw)
{
    debugLog("giverectangle id:%u", regs->r[0]);

    uint32_t id = regs->r[0];
    const Rect<OS::Unit>* box = (const Rect<OS::Unit>*)regs->r[1];
    const Draw::DimensionlessTransform* transform = (const Draw::DimensionlessTransform*)regs->r[2];
    const Point<OS::Millipoint>* bottomLeft = (const Point<OS::Millipoint>*)regs->r[3];
    const uint32_t bgColour = regs->r[4];

    // FIXME: Check for null and error?

    return PDriver::giveRectangle(id, *box, *transform, *bottomLeft, bgColour).toKernelOSError();
}

_kernel_oserror* PDriver_DrawPage_Handler(int number,
                                          _kernel_swi_regs* regs,
                                          void* pw)
{
    debugLog("drawpage copies:%u seq:%u", regs->r[0] & 0xffffff, regs->r[2]);

    uint32_t copiesRemaining = regs->r[0];
    Rect<OS::Unit>* rect = (Rect<OS::Unit>*)regs->r[1];
    uint32_t sequenceNumber = regs->r[2];
    const char* realPageNumber = (const char*)regs->r[3];
    uint32_t rectId;

    if (rect == nullptr) {
        MsgCode& msg(CoreWS::instance().messages);
        return msg.lookupError(ErrorBlock_PrintRectanglesMiss).toKernelOSError();
    }

    MyError err = PDriver::drawPage(copiesRemaining, *rect, sequenceNumber, realPageNumber, rectId);
    if (err)
        return err.toKernelOSError();

    regs->r[0] = copiesRemaining;
    regs->r[2] = rectId;

    return nullptr;
}

_kernel_oserror* PDriver_GetRectangle_Handler(int number,
                                              _kernel_swi_regs* regs,
                                              void* pw)
{
    debugLog("getrectangle");

    Rect<OS::Unit>* rect = (Rect<OS::Unit>*)regs->r[1];
    uint32_t copiesRemaining;
    uint32_t rectId;

    if (rect == nullptr) {
        MsgCode& msg(CoreWS::instance().messages);
        return msg.lookupError(ErrorBlock_PrintRectanglesMiss).toKernelOSError();
    }

    MyError err = PDriver::getRectangle(*rect, copiesRemaining, rectId);
    if (err)
        return err.toKernelOSError();

    debugLog("getrectangle returning copies remaining:%x", copiesRemaining);

    regs->r[0] = copiesRemaining;
    regs->r[2] = rectId;

    return nullptr;
}

_kernel_oserror* PDriver_CancelJob_Handler(int number,
                                           _kernel_swi_regs* regs,
                                           void* pw)
{
    debugLog("canceljob %u", regs->r[0]);

    return PDriver::cancelJob(OS::Regs(regs)).toKernelOSError();
}

_kernel_oserror* PDriver_ScreenDump_Handler(int number,
                                            _kernel_swi_regs* regs,
                                            void* pw)
{
    debugLog("screendump r0:%u", regs->r[0]);
    return PDriver::screenDump(OS::Regs(regs)).toKernelOSError();
}

_kernel_oserror* PDriver_DeclareFont_Handler(int number,
                                             _kernel_swi_regs* regs,
                                             void* pw)
{
    debugLog("declarefont handle:%u flags:%u", regs->r[0], regs->r[2]);

    uint32_t fontHandle = regs->r[0];
    const char* name = (const char *)(uintptr_t)regs->r[1];
    uint32_t flags = regs->r[2];

    return PDriver::declareFont(fontHandle, name, flags).toKernelOSError();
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
    debugLog("canceljobwitherror file:%u err:%p",
             regs->r[0],
             (void*)(uintptr_t)regs->r[1]);
CoreWS& ws = CoreWS::instance();
return ws.messages.lookupError(ErrorBlock_PDumperInUse).toKernelOSError();

    FileHandle toCancel = regs->r[0];
    MyError withError = (_kernel_oserror*)regs->r[1];
    return PDriver::cancelJobWithError(toCancel, withError).toKernelOSError();
}

_kernel_oserror* PDriver_InsertIllustration_Handler(int number,
                                                    _kernel_swi_regs* regs,
                                                    void* pw)
{
    debugLog("insertillustration file:%u", regs->r[0]);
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
    debugLog("setdriver %u %u %u %u %u",
             regs->r[1], regs->r[2], regs->r[3], regs->r[4], regs->r[5]);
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

    uint32_t reason = regs->r[0];
    debugLog("miscop op:0x%x", reason);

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
