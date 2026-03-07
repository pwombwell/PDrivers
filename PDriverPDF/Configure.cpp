#include "Core/PDriver.h"
#include "Configure.h"

#include "GlobalWS.h"

#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include "RLib/Error.h"

#include <string.h>

/* Error blocks from assembler. */
DECLARE_INTERNAT_ERROR_BLOCK(PrintBadSetPrinter);
DECLARE_INTERNAT_ERROR_BLOCK(PrintColourNotConfig);
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoScreenDump);
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoIncludedFiles);
DECLARE_INTERNAT_ERROR_BLOCK(PrintBadFeatures);

extern const uint32_t VarType_String;

extern const uint32_t PDriverColour_Greys;
extern const uint32_t PDriverInfo_TransformedSprites;
extern const uint32_t PDriverInfo_TransformedFonts;
extern const uint32_t PDriverInfo_ArbitraryTransforms;
extern const uint32_t PDriverInfo_MiscOp;
extern const uint32_t PDriverInfo_SetDevice;
extern const uint32_t PDriverInfo_DeclareFont;
extern const uint32_t PDriverInfo_DrawPageFlags;

static const char prologue_name[] = "PDriver$PSprologue";
static const char prologue_val[] = "Printers:ps.PSfiles.PSprolog";
static const char prologue2_name[] = "PDriver$PSprologue2";
static const char prologue2_val[] = "Printers:ps.PSfiles.PSprolog2";
static const char epilogue_name[] = "PDriver$PSepilogue";
static const char epilogue_val[] = "Printers:ps.PSfiles.PSepilog";
static const char extra_name[] = "PDriver$PSextra";
static const char extra_val[] = "";

static const char title_string[] = "PDriverPDF";

static _kernel_oserror *ensure_var_default(const char *name, const char *value)
{
    // Test if a var is set, if not, set it.
    int len, context;
    OS::VarType type;
    OS::xreadVarValSize(name, 0, OS::VarType_String,
                        len, context, type);

    if (len == 0)
        return OS::xsetVarVal(name, value, strlen(value), 0, OS::VarType_String,
                              context, type);

        return nullptr;
}

_kernel_oserror* configure_init(CoreWS& ws)
{
    PDriverWS* psWS = (PDriverWS *)&ws;
    _kernel_oserror* err;

    /* Initialise data for PDriver_Info and PDriver_PageSize calls. */
    ws.globalInfo.pixelResX = 300;
    ws.globalInfo.pixelResY = 300;

    const int features = PDriverInfo::Colour_Colour |
                         PDriverInfo::Plotting_TransformedSprites |
                         PDriverInfo::Plotting_TransformedFonts |
                         PDriverInfo::Plotting_DrawPageFlags |
                         PDriverInfo::Features_ArbitraryTransforms |
                         PDriverInfo::Features_MiscOp |
                         PDriverInfo::Features_SetDevice |
                         PDriverInfo::Features_DeclareFont;
    ws.globalInfo.features = PDriverInfo::Features(features); 

    ws.globalInfo.printerName = nullptr;
    ws.globalInfo.htoneResX = 40;
    ws.globalInfo.htoneResY = 40;
    ws.globalInfo.printer = nullptr;

    // Picked up from LaserWriter.
    ws.pageSize.width = 594960;
    ws.pageSize.height = 841920;
    ws.pageSize.leftX = 17280;
    ws.pageSize.bottomY = 22080;
    ws.pageSize.rightX = 577680;
    ws.pageSize.topY = 819840;

    /* Initialise to not adding CTRL-D's to the ends of jobs, to not doing
     * auto-accent generation, and to not Level2.
     */
    psWS->globalusectrld = 0;
    psWS->globalaccents = 0;
    psWS->globallevel2 = 0;

    /* Initialise to inteligent prologue generation. */
    psWS->globalverbose = 0;

    /* Set up default values (if necessary) for the environment variables. */
    if ((err = ensure_var_default(prologue_name, prologue_val)) != nullptr)
        return err;
    if ((err = ensure_var_default(prologue2_name, prologue2_val)) != nullptr)
        return err;
    if ((err = ensure_var_default(epilogue_name, epilogue_val)) != nullptr)
        return err;
    if ((err = ensure_var_default(extra_name, extra_val)) != nullptr)
        return err;

    /* Initialise the temporary sprite area. */
    psWS->sprarea.header.initialiseCheekily(sizeof(psWS->sprarea));

    return nullptr;
}

void configure_finalise(CoreWS& ws) {
    (void)ws;
    /* Debug close only in assembler builds; nothing to do here. */
}

_kernel_oserror *configure_setprinter(CoreWS& ws) {
    return LookupSingle(ws, ErrorBlock_PrintBadSetPrinter);
}

_kernel_oserror *configure_setdriver(const CoreSetDriverArgs *args,
                                    CoreWS& ws) {
    PDriverWS& psWS = *(PDriverWS *)&ws;
    uint32_t flags = args ? args->r1 : 0;
    psWS.globalusectrld = (flags & 0x1u) ? 0xFFu : 0;
    psWS.globalverbose = (flags & 0x2u) ? 0xFFu : 0;
    psWS.globalaccents = (flags & 0x4u) ? 0xFFu : 0;
    psWS.globallevel2 = (flags & 0x8u) ? 0xFFu : 0;
    return nullptr;
}

_kernel_oserror *configure_vetinfo(int* regs)
{
    // Nothing to vet.
    UNUSED(regs);
    return nullptr;
}

_kernel_oserror *configure_makeerror(uint32_t mask,
                                    uint32_t value,
                                    uint32_t features,
                                    CoreWS& ws)
{
    UNUSED(mask);

    uint32_t mismatch = value ^ features;

    /* If configured for colour, ignore colour request mismatch. */
    if (features & 0x1u) {
        mismatch &= ~0x1u;
    }

    /* Ignore colour restriction mismatches. */
    mismatch &= ~0x6u;

    /* Ignore plot capability mismatches. */
    mismatch &= ~0x700u;

    /* Ignore transform ability mismatches. */
    mismatch &= ~0x2000000u;

    if (mismatch == 0) {
        return nullptr;
    }

    /* Match the assembler's conditional selection of the error token. */
    const ErrorView *err_block = &ErrorBlock_PrintColourNotConfig;
    if ((mismatch & 0x1u) == 0) {
        err_block = &ErrorBlock_PrintNoScreenDump;
        if ((mismatch & 0x1000000u) == 0) {
            err_block = &ErrorBlock_PrintNoIncludedFiles;
            if ((mismatch & 0x4000000u) == 0) {
                err_block = &ErrorBlock_PrintBadFeatures;
            }
        }
    }

    return LookupError(ws, *err_block, title_string);
}
