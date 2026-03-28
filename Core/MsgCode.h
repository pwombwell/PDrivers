#ifndef CORE_MSGCODE_H
#define CORE_MSGCODE_H

#include "kernel.h"

#include "RLib/RLib.h"
#include "RLib/OS/Error.h"
#include "RLib/MessageTrans.h"

DECLARE_INTERNAT_ERROR_BLOCK(Escape, "Escape");
DECLARE_INTERNAT_ERROR_BLOCK(HeapFail_Alloc, "HeapFailAlloc");

// List of error blocks that refer to the Messages file.
DECLARE_INTERNAT_ERROR_BLOCK(PrintBadFeatures, "BadFeat");
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoJobSelected, "NoJbSel");
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoSuchJob, "NoJob");
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoCurrentPage, "NoPage");
DECLARE_INTERNAT_ERROR_BLOCK(PrintPrintingPage, "PrintP");
DECLARE_INTERNAT_ERROR_BLOCK(PrintInvalidCopies, "BadCops");
DECLARE_INTERNAT_ERROR_BLOCK(PrintBadHalftone, "BadHton");
DECLARE_INTERNAT_ERROR_BLOCK(PrintCancelled, "PCancel");
DECLARE_INTERNAT_ERROR_BLOCK(PrintNotOnePage, "NotOneP");
DECLARE_INTERNAT_ERROR_BLOCK(PrintOverflow, "BufOFlo");
DECLARE_INTERNAT_ERROR_BLOCK(PrintBadMiscOp, "BadMOp");
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoDuplicates, "NoDup");
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoColour, "NoCol");
DECLARE_INTERNAT_ERROR_BLOCK(PrintColourNotConfig, "NotConf");
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoScreenDump, "NoSDump");
DECLARE_INTERNAT_ERROR_BLOCK(PrintBadTransform, "BadTran");
DECLARE_INTERNAT_ERROR_BLOCK(PrintRectanglesMiss, "RecMiss");
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoFreeMemory, "NoMem");
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoIncludedFiles, "NoIncl");
DECLARE_INTERNAT_ERROR_BLOCK(PrintBadSetPrinter, "NoPDSet");
DECLARE_INTERNAT_ERROR_BLOCK(PrintJPEGNoSupp, "JPNoSup");
DECLARE_INTERNAT_ERROR_BLOCK(PrintInUse, "PDrUsed");
DECLARE_INTERNAT_ERROR_BLOCK(PDumperUndeclared, "PDUndec");
DECLARE_INTERNAT_ERROR_BLOCK(PDumperTooOld, "TooOld");
DECLARE_INTERNAT_ERROR_BLOCK(PDumperDuplicateModule, "DupPDNo");
DECLARE_INTERNAT_ERROR_BLOCK(PDumperBadStrip, "BadStrp");
DECLARE_INTERNAT_ERROR_BLOCK(PDumperInUse, "PDuUsed");
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantPrinterVDU, "NoVDU");
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantVDU4, "NoVDU4");
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantModeChange, "NoModCh");
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantThisVDU23, "NoVDU23");
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantHorizFill, "NoHFill");
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantFloodFill, "NoFFill");
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantCopyMove, "NoBlkOp");
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantUndefPlot, "NoUPlot");
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantDrawPlot, "NoDPlot");
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantThisFill, "NoFill");
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantThisFontPaint, "NoFPnt");
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantThisSpriteOp, "NoSprOp");

DECLARE_INTERNAT_ERROR_BLOCK(BadPathElement, "PathEl");
DECLARE_INTERNAT_ERROR_BLOCK(BadPathSequence, "PathSeq");

#if !DoFontSpriteVdu
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantFontSpriteVDU, "NoFSVDU");
#endif

#if VectorErrors
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantUnkColV, "PrintCantUnkColV");
#endif

#if DoFontSpriteVdu
DECLARE_INTERNAT_ERROR_BLOCK(FontTooLong, "FontTooLong");
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoCurrentSprite, "PrintNoCurrentSprite");
#endif

// Internationalisation helpers (mirrors Core/MsgCode.s).
class MsgCode {
public:
    MsgCode() : m_shared(nullptr) { }

    MyError open();
    void close();

    template<size_t N>
    MyError lookupError(const OS::ErrorBlock<N>& error,
                        const char* param0 = nullptr,
                        const char* param1 = nullptr,
                        const char* param2 = nullptr,
                        const char* param3 = nullptr);

    // Lookup a token without substitution.
    MyError lookupSingle(const OS::ErrorView& token);

    // Lookup a token string.
    MyError lookupToken(const char* token,
                        const char*& result, uint32_t& resultLen);

    MyError lookup(const char* token,
                   char* buffer, uint32_t bufferLen,
                   const char* param0 = nullptr,
                   const char* param1 = nullptr,
                   const char* param2 = nullptr,
                   const char* param3 = nullptr);

    // Entry point for Service_PDriverGetMessages.
    void serviceMessages(_kernel_swi_regs* r);

    // Helper to auto-close messagetrans.
    class ScopedOpen {
    public:
        ScopedOpen(MsgCode& msgs) : m_msgs(msgs), m_open(false) { }
        ~ScopedOpen() {
            if (m_open)
                m_msgs.close();
        }

        MsgCode& operator*() const { return m_msgs; }

        MyError open() {
            MyError err = m_msgs.open();
            if (err)
                return err;
            
            m_open = true;

            return nullptr;
        }

        // Optional force-early-close.
        void close() {
            if (!m_open)
                return;

            m_msgs.close();
            m_open = false;
        }

    private:
        MsgCode& m_msgs;
        bool     m_open;
    };

private:
    MyError lookupError(const OS::ErrorView& error,
                        const char* param0, const char* param1,
                        const char* param2, const char* param3);

private:
#if 0
    // MessageTrans workspace (4 words + bool to flag if open - in BlockState)
    // Only used if PrivMesssages <> "" (or, in C++, #ifndef). However, this
    // code path is nonsense in the original ARM code - it corrupts, and
    // uses incorrect, registers.
    MessageTrans::BlockState m_private;
#endif

    // SharedMessages is a reference-counted MessageTrans block allocated in
    // the RMA that's literally shared between all PDrivers.
    struct SharedMessages : MessageTrans::Block {
        uint32_t refCount;
    };

    SharedMessages* m_shared;

    // Error buffer for our simple MessageTrans lookups.
    OS::MaxErrorBlock buffer;
};

template<size_t N>
MyError MsgCode::lookupError(const OS::ErrorBlock<N>& error,
                             const char* param0, const char* param1,
                             const char* param2, const char* param3)
{
    // Simplify the template, but as a private method.
    return lookupError((const OS::ErrorView&)error, param0, param1, param2, param3);
}

#endif
