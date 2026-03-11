#ifndef CORE_MSGCODE_H
#define CORE_MSGCODE_H

#include "RLib/Error.h"

class CoreWS;
class ErrorView;

DECLARE_INTERNAT_ERROR_BLOCK(Escape);
DECLARE_INTERNAT_ERROR_BLOCK(HeapFail_Alloc);

// List of error blocks that refer to the Messages file.
DECLARE_INTERNAT_ERROR_BLOCK(PrintBadFeatures);
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoJobSelected);
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoSuchJob);
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoCurrentPage);
DECLARE_INTERNAT_ERROR_BLOCK(PrintPrintingPage);
DECLARE_INTERNAT_ERROR_BLOCK(PrintInvalidCopies);
DECLARE_INTERNAT_ERROR_BLOCK(PrintBadHalftone);
DECLARE_INTERNAT_ERROR_BLOCK(PrintCancelled);
DECLARE_INTERNAT_ERROR_BLOCK(PrintNotOnePage);
DECLARE_INTERNAT_ERROR_BLOCK(PrintOverflow);
DECLARE_INTERNAT_ERROR_BLOCK(PrintBadMiscOp);
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoDuplicates);
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoColour);
DECLARE_INTERNAT_ERROR_BLOCK(PrintColourNotConfig);
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoScreenDump);
DECLARE_INTERNAT_ERROR_BLOCK(PrintBadTransform);
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoIncludedFiles);
DECLARE_INTERNAT_ERROR_BLOCK(PrintBadSetPrinter);
DECLARE_INTERNAT_ERROR_BLOCK(PDumperUndeclared);
DECLARE_INTERNAT_ERROR_BLOCK(PDumperTooOld);
DECLARE_INTERNAT_ERROR_BLOCK(PDumperDuplicateModule);
DECLARE_INTERNAT_ERROR_BLOCK(PDumperBadStrip);
DECLARE_INTERNAT_ERROR_BLOCK(PDumperInUse);
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantPrinterVDU);
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantVDU4);
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantModeChange);
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantThisVDU23);
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantHorizFill);
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantFloodFill);
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantCopyMove);
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantUndefPlot);
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantDrawPlot);
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantThisFill);
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantThisFontPaint);

DECLARE_INTERNAT_ERROR_BLOCK(BadPathElement);
DECLARE_INTERNAT_ERROR_BLOCK(BadPathSequence);

#if !DoFontSpriteVdu
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantFontSpriteVDU);
#endif

#if VectorErrors
DECLARE_INTERNAT_ERROR_BLOCK(PrintCantUnkColV);
#endif

#if DoFontSpriteVdu
DECLARE_INTERNAT_ERROR_BLOCK(FontTooLong);
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoCurrentSprite);
#endif

DECLARE_INTERNAT_ERROR_BLOCK(HeapFail_Alloc);

/* Internationalisation helpers (mirrors Core/MsgCode.s). */

/* Open and close the shared/private messages files. */
_kernel_oserror *OpenMessages(CoreWS& ws);
void CloseMessages(CoreWS& ws);

/* Lookup an error token with optional %0 substitution. */
_kernel_oserror *LookupError(CoreWS& ws, const ErrorView& error,
                             const char* param0 = nullptr,
                             const char* param1 = nullptr,
                             const char* param2 = nullptr,
                             const char* param3 = nullptr);

/* Lookup a token without substitution. */
_kernel_oserror *LookupSingle(CoreWS& ws, const ErrorView& token);

/* Lookup a token string. */
_kernel_oserror *LookupToken(CoreWS& ws, const char* token,
                             const char*& result, uint32_t& resultLen);

/* Service handler for shared messages block. */
void ServiceMessages(CoreWS& ws, uint32_t *r1, uint32_t *r3);

#endif
