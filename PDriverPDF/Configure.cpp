#include "PDriverPDF/Configure.h"

#include "Core/MsgCode.h"
#include "Core/PDriver.h"
#include "Core/OS.h"
#include "PDriverPDF/GlobalWS.h"

#include <string.h>

/* Error blocks from assembler. */
extern const _kernel_oserror ErrorBlock_PrintBadSetPrinter;
extern const _kernel_oserror ErrorBlock_PrintColourNotConfig;
extern const _kernel_oserror ErrorBlock_PrintNoScreenDump;
extern const _kernel_oserror ErrorBlock_PrintNoIncludedFiles;
extern const _kernel_oserror ErrorBlock_PrintBadFeatures;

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

        return NULL;
}

_kernel_oserror *configure_init(CoreGlobalWorkspace *core_ws) {
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err;

    /* Initialise data for PDriver_Info and PDriver_PageSize calls. */
    core_ws->globalInfo.pixelResX = 300;
    core_ws->globalInfo.pixelResY = 300;
    const int features = PDriverInfo::Colour_Colour |
                         PDriverInfo::Plotting_TransformedSprites |
                         PDriverInfo::Plotting_TransformedFonts |
                         PDriverInfo::Plotting_DrawPageFlags |
                         PDriverInfo::Features_ArbitraryTransforms |
                         PDriverInfo::Features_MiscOp |
                         PDriverInfo::Features_SetDevice |
                         PDriverInfo::Features_DeclareFont;
    core_ws->globalInfo.features = PDriverInfo::Features(features); 
    core_ws->globalInfo.name = nullptr;
    core_ws->globalInfo.htoneResX = 40;
    core_ws->globalInfo.htoneResY = 40;
    core_ws->globalInfo.printer = nullptr;

    // Picked up from LaserWriter.
    core_ws->size_globalwidth = 594960;
    core_ws->size_globalheight = 841920;
    core_ws->size_globalleftX = 17280;
    core_ws->size_globalbottomY = 22080;
    core_ws->size_globalrightX = 577680;
    core_ws->size_globaltopY = 819840;

    /* Initialise to not adding CTRL-D's to the ends of jobs, to not doing
     * auto-accent generation, and to not Level2.
     */
    ps_ws->globalusectrld = 0;
    ps_ws->globalaccents = 0;
    ps_ws->globallevel2 = 0;

    /* Initialise to inteligent prologue generation. */
    ps_ws->globalverbose = 0;

    /* Set up default values (if necessary) for the environment variables. */
    err = ensure_var_default(prologue_name, prologue_val);
    if (err) {
        return err;
    }
    err = ensure_var_default(prologue2_name, prologue2_val);
    if (err) {
        return err;
    }
    err = ensure_var_default(epilogue_name, epilogue_val);
    if (err) {
        return err;
    }
    err = ensure_var_default(extra_name, extra_val);
    if (err) {
        return err;
    }

    /* Initialise the temporary sprite area. */
    {
        uint32_t sprarea_len = (uint32_t)sizeof(ps_ws->sprarea);
#if Medusa
        sprarea_len += (uint32_t)sizeof(ps_ws->sprarea_data);
        sprarea_len += (uint32_t)sizeof(ps_ws->sprarea_mskdata);
#else
        sprarea_len += (uint32_t)sizeof(ps_ws->sprarea_data);
#endif

        /* Sprite area control block: saEnd=0, saNumber=4, saFirst=8, saFree=12. */
        uint32_t *sa = (uint32_t *)ps_ws->sprarea;
        sa[0] = sprarea_len;
        sa[1] = 0;
        sa[2] = 16;
        sa[3] = 16;
    }

    return NULL;
}

void configure_finalise(CoreGlobalWorkspace *core_ws) {
    (void)core_ws;
    /* Debug close only in assembler builds; nothing to do here. */
}

_kernel_oserror *configure_setprinter(CoreGlobalWorkspace *core_ws) {
    return LookupSingle(core_ws, &ErrorBlock_PrintBadSetPrinter);
}

_kernel_oserror *configure_setdriver(const CoreSetDriverArgs *args,
                                    CoreGlobalWorkspace *core_ws) {
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    uint32_t flags = args ? args->r1 : 0;
    ps_ws->globalusectrld = (flags & 0x1u) ? 0xFFu : 0;
    ps_ws->globalverbose = (flags & 0x2u) ? 0xFFu : 0;
    ps_ws->globalaccents = (flags & 0x4u) ? 0xFFu : 0;
    ps_ws->globallevel2 = (flags & 0x8u) ? 0xFFu : 0;
    return NULL;
}

_kernel_oserror *configure_vetinfo(_kernel_swi_regs* regs)
{
    // Nothing to vet.
    UNUSED(regs);
    return NULL;
}

_kernel_oserror *configure_makeerror(uint32_t mask,
                                    uint32_t value,
                                    uint32_t features,
                                    CoreGlobalWorkspace *core_ws)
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
        return NULL;
    }

    /* Match the assembler's conditional selection of the error token. */
    const _kernel_oserror *err_block = &ErrorBlock_PrintColourNotConfig;
    if ((mismatch & 0x1u) == 0) {
        err_block = &ErrorBlock_PrintNoScreenDump;
        if ((mismatch & 0x1000000u) == 0) {
            err_block = &ErrorBlock_PrintNoIncludedFiles;
            if ((mismatch & 0x4000000u) == 0) {
                err_block = &ErrorBlock_PrintBadFeatures;
            }
        }
    }

    return LookupError(core_ws, err_block, title_string);
}
