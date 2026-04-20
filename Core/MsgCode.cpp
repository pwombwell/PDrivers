#include "swis.h"

#include "PDriver.h"
#include "MsgCode.h"

#include "OS.h"
#include "Workspace.h"

#include "RLib/OS/Error.h"
#include "RLib/MessageTrans.h"

#include <stdio.h>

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

MyError MsgCode::open()
{
    MyError err;

    if (m_shared) {
        m_shared->refCount++;
        return nullptr;
    }

    // Ask other PDrivers to give us m_shared, if they have one.
    uint32_t serviced;
    if ((err = _swix(OS_ServiceCall, _IN(1)|_OUT(1)|_OUT(3),
                        Service_PDriverGetMessages, &serviced, &m_shared)) != nullptr)
        return err;

    if (serviced == Service_Serviced && m_shared) {
        m_shared->refCount++;
        return nullptr;
    }

    // Must use OS_Module to claim as other modules may free it.
    // malloc() doesn't always map directly to OS_Module Claim.
    void* block = nullptr;
    if ((err = rma_claim(sizeof(SharedMessages), block)) != nullptr)
        return err;

    SharedMessages* shared = (SharedMessages*)block;
    shared->refCount = 0;

    if ((err = MessageTrans::xopenFile(*shared,
            "Resources:$.Resources.PDrivers.Messages")) != nullptr)
    {
        rma_free(shared);
        return err;
    }

    m_shared = shared;
    m_shared->refCount++;

    return nullptr;
}

void MsgCode::close()
{
    if (!m_shared || m_shared->refCount == 0)
        return;

    m_shared->refCount--;
    if (m_shared->refCount != 0)
        return;

    MessageTrans::xcloseFile(*m_shared);
    rma_free(m_shared);
    m_shared = nullptr;
}

MyError MsgCode::lookupError(OS::ErrorView token,
                             const char* param0, const char* param1,
                             const char* param2, const char* param3)
{
    MyError err = open();
    if (err)
        return err;

    sprintf(buffer.errmess, "Hello!");

    static _kernel_oserror e;
const uint32_t* raw = (const uint32_t*)token.data();
sprintf(e.errmess,
        "tokobj=%p data=%p *data=%08x msg='%.8s'",
        &token,
        raw,
        raw ? *raw : 0,
        raw ? (const char*)(raw + 1) : "<null>");
return &e;

    // `translated` could be a pointer to our workspaces's error buffer,
    // or the passed in 'error' if the lookup failed. Or, potentially,
    // a MessageTrans buffer if there're no shared messages.
    MyError translated = MessageTrans::xerrorLookup(token,
                                                    *m_shared,
                                                    buffer,
                                                    param0, param1,
                                                    param2, param3);
const _kernel_oserror* out = translated.toKernelOSError();

sprintf(e.errmess,
        "tok=%p out=%p tok_num=%d tok_msg='%s' out_num=%d out_msg='%s'",
        token.data(),
        out,
        token.errnum(),
        (token.message()) ? token.message() : "<null>",
        out ? out->errnum : -1,
        (out && out->errmess[0]) ? out->errmess : "<null>");

    close();

    return &e; //translated;
}

MyError MsgCode::lookupToken(const char* token,
                             const char*& result, uint32_t& resultLen)
{
    MyError err = open();
    if (err)
        return err;

    err = MessageTrans::lookup(*m_shared, token, result, resultLen);

    close();

    return err;
}

MyError MsgCode::lookup(const char* token, char* buffer, uint32_t bufferLen,
                        const char* param0, const char* param1,
                        const char* param2, const char* param3)
{
    return MessageTrans::lookup(*m_shared, token, buffer, bufferLen,
                                param0, param1, param2, param3);
}

void MsgCode::serviceMessages(_kernel_swi_regs* r)
{
    r->r[3] = (int32_t)m_shared;

    if (m_shared != nullptr)
        r->r[1] = Service_Serviced;
}
