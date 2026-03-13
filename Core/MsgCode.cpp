#include "PDriver.h"
#include "MsgCode.h"

#include "OS.h"
#include "Workspace.h"

#include "RLib/Error.h"
#include "RLib/MessageTrans.h"

MAKE_INTERNAT_ERROR_BLOCK(Escape, "Escape");
MAKE_INTERNAT_ERROR_BLOCK(HeapFail_Alloc, "HeapFailAlloc");

MAKE_INTERNAT_ERROR_BLOCK(PrintBadFeatures, "BadFeat");
MAKE_INTERNAT_ERROR_BLOCK(PrintNoJobSelected, "NoJbSel");
MAKE_INTERNAT_ERROR_BLOCK(PrintNoSuchJob, "NoJob");
MAKE_INTERNAT_ERROR_BLOCK(PrintNoCurrentPage, "NoPage");
MAKE_INTERNAT_ERROR_BLOCK(PrintPrintingPage, "PrintP");
MAKE_INTERNAT_ERROR_BLOCK(PrintInvalidCopies, "BadCops");
MAKE_INTERNAT_ERROR_BLOCK(PrintBadHalftone, "BadHton");
MAKE_INTERNAT_ERROR_BLOCK(PrintCancelled, "PCancel");
MAKE_INTERNAT_ERROR_BLOCK(PrintNotOnePage, "NotOneP");
MAKE_INTERNAT_ERROR_BLOCK(PrintOverflow, "BufOFlo");
MAKE_INTERNAT_ERROR_BLOCK(PrintBadMiscOp, "BadMOp");
MAKE_INTERNAT_ERROR_BLOCK(PrintNoDuplicates, "NoDup");
MAKE_INTERNAT_ERROR_BLOCK(PrintNoColour, "NoCol");
MAKE_INTERNAT_ERROR_BLOCK(PrintColourNotConfig,"NotConf");
MAKE_INTERNAT_ERROR_BLOCK(PrintNoScreenDump, "NoSDump");
MAKE_INTERNAT_ERROR_BLOCK(PrintBadTransform, "BadTran");
MAKE_INTERNAT_ERROR_BLOCK(PrintRectanglesMiss, "RecMiss");
MAKE_INTERNAT_ERROR_BLOCK(PrintNoFreeMemory, "NoMem");
MAKE_INTERNAT_ERROR_BLOCK(PrintNoIncludedFiles, "NoIncl");
MAKE_INTERNAT_ERROR_BLOCK(PrintBadSetPrinter, "NoPDSet");
MAKE_INTERNAT_ERROR_BLOCK(PrintJPEGNoSupp, "JPNoSup");
MAKE_INTERNAT_ERROR_BLOCK(PrintInUse, "PDrUsed");
MAKE_INTERNAT_ERROR_BLOCK(PDumperUndeclared, "PDUndec");
MAKE_INTERNAT_ERROR_BLOCK(PDumperTooOld, "TooOld");
MAKE_INTERNAT_ERROR_BLOCK(PDumperDuplicateModule, "DupPDNo");
MAKE_INTERNAT_ERROR_BLOCK(PDumperBadStrip, "BadStrp");
MAKE_INTERNAT_ERROR_BLOCK(PDumperInUse, "PDuUsed");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantPrinterVDU, "NoVDU");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantVDU4, "NoVDU4");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantModeChange, "NoModCh");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantThisVDU23, "NoVDU23");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantHorizFill, "NoHFill");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantFloodFill, "NoFFill");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantCopyMove, "NoBlkOp");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantUndefPlot, "NoUPlot");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantDrawPlot, "NoDPlot");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantThisFill, "NoFill");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantThisFontPaint, "NoFPnt");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantThisSpriteOp, "NoSprOp");

MAKE_INTERNAT_ERROR_BLOCK(BadPathElement, "PathEl");
MAKE_INTERNAT_ERROR_BLOCK(BadPathSequence, "PathSeq");

#if !DoFontSpriteVdu
MAKE_INTERNAT_ERROR_BLOCK(PrintCantFontSpriteVDU, "NoFSVDU");
#endif

#if VectorErrors
MAKE_INTERNAT_ERROR_BLOCK(PrintCantUnkColV, "PrintCantUnkColV");
#endif

static const char* const kMessagesName =
    "Resources:$.Resources.PDrivers.Messages";

_kernel_oserror* OpenMessages(CoreWS& ws)
{
    _kernel_oserror* err;
    SharedMessages* shared = ws.sharedMessages;

    if (!shared) {
        bool serviced = false;
        if ((err = XOS_ServicePDriverGetMessages(serviced, shared)) != nullptr)
            return err;

        if (!serviced || !shared) {
            void* block = nullptr;
            if ((err = rma_claim(sizeof(SharedMessages), block)) != nullptr)
                return err;

            shared = (SharedMessages*)block;
            shared->refCount = 0u;

            if ((err = MessageTrans::xopenFile(*shared, kMessagesName)) != nullptr) {
                rma_free(shared);
                return err;
            }
        }

        ws.sharedMessages = shared;
    }

    shared->refCount++;
    return nullptr;
}

void CloseMessages(CoreWS& ws)
{
    SharedMessages* shared = ws.sharedMessages;
    if (!shared || shared->refCount == 0u)
        return;

    shared->refCount--;
    if (shared->refCount != 0u)
        return;

    MessageTrans::xcloseFile(*shared);
    rma_free(shared);
    ws.sharedMessages = nullptr;
}

_kernel_oserror* LookupError(CoreWS& ws, const ErrorView& error,
                             const char* param0, const char* param1,
                             const char* param2, const char* param3)
{
    _kernel_oserror* err = OpenMessages(ws);
    if (err)
        return err;

    Error& translated = MessageTrans::xerrorLookup(error,
                                                   *ws.sharedMessages,
                                                   ws.error_buffer,
                                                   param0, param1,
                                                   param2, param3);

    CloseMessages(ws);
    return &translated;
}

_kernel_oserror* LookupSingle(CoreWS& ws, const ErrorView& token)
{
    return LookupError(ws, token, nullptr, nullptr, nullptr, nullptr);
}

_kernel_oserror* LookupToken(CoreWS& ws, const char* token,
                             const char*& result, uint32_t& resultLen)
{
    _kernel_oserror* err = OpenMessages(ws);
    if (err)
        return err;

    err = MessageTrans::xlookup(*ws.sharedMessages, token, result, resultLen);
    CloseMessages(ws);

    return err;
}

void ServiceMessages(CoreWS& ws, uint32_t *r1, uint32_t *r3)
{
    if (r3)
        *r3 = (uint32_t)(uintptr_t)ws.sharedMessages;

    if (r1 && ws.sharedMessages)
        *r1 = Service_Serviced;
}
