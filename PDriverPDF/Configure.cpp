#include "Core/PDriver.h"
#include "Configure.h"

#include "GlobalWS.h"

#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include "RLib/OS/Error.h"

#include <string.h>

extern const uint32_t VarType_String;

extern const uint32_t PDriverColour_Greys;
extern const uint32_t PDriverInfo_TransformedSprites;
extern const uint32_t PDriverInfo_TransformedFonts;
extern const uint32_t PDriverInfo_ArbitraryTransforms;
extern const uint32_t PDriverInfo_MiscOp;
extern const uint32_t PDriverInfo_SetDevice;
extern const uint32_t PDriverInfo_DeclareFont;
extern const uint32_t PDriverInfo_DrawPageFlags;

PDriverWS* PDriverWS::s_instance = nullptr;

PDriverWS& PDriverWS::instance()
{
    if (s_instance == nullptr)
        s_instance = new PDriverWS;

    return *s_instance;
}

static const char prologue_name[] = "PDriver$PSprologue";
static const char prologue_val[] = "Printers:ps.PSfiles.PSprolog";
static const char prologue2_name[] = "PDriver$PSprologue2";
static const char prologue2_val[] = "Printers:ps.PSfiles.PSprolog2";
static const char epilogue_name[] = "PDriver$PSepilogue";
static const char epilogue_val[] = "Printers:ps.PSfiles.PSepilog";
static const char extra_name[] = "PDriver$PSextra";
static const char extra_val[] = "";

static const char title_string[] = "PDriverPDF";

static MyError ensure_var_default(const char *name, const char *value)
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

MyError configure_init(CoreWS& ws)
{
    PDriverWS* psWS = (PDriverWS *)&ws;
    MyError err;

    /* Initialise data for PDriver_Info and PDriver_PageSize calls. */
    const uint32_t pixelResX = 300;
    const uint32_t pixelResY = 300;

    const PDriverInfo::Features features = PDriverInfo::Colour_Colour |
                                           PDriverInfo::Plotting_TransformedSprites |
                                           PDriverInfo::Plotting_TransformedFonts |
                                           PDriverInfo::Plotting_DrawPageFlags |
                                           PDriverInfo::Features_ArbitraryTransforms |
                                           PDriverInfo::Features_MiscOp |
                                           PDriverInfo::Features_SetDevice |
                                           PDriverInfo::Features_DeclareFont;
    const char* printerName = nullptr;
    const uint32_t htoneResX = 40;
    const uint32_t htoneResY = 40;
    const uint32_t printer = 0;
    ws.globalInfo = SetPDriverInfo(pixelResX, pixelResY, features, printerName,
                                   htoneResX, htoneResY, printer);

    // Picked up from LaserWriter.
    ws.pageSize.size.width = 594960;
    ws.pageSize.size.height = 841920;
    ws.pageSize.rect.x0 = 17280;
    ws.pageSize.rect.y0 = 22080;
    ws.pageSize.rect.x1 = 577680;
    ws.pageSize.rect.y1 = 819840;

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
    psWS->sprarea.area.view().initialiseCheekily(sizeof(psWS->sprarea));

    return nullptr;
}

void configure_finalise(CoreWS& ws)
{
    (void)ws;
    /* Debug close only in assembler builds; nothing to do here. */
}

MyError configure_setprinter(CoreWS& ws)
{
    return ws.messages.lookupSingle(ErrorBlock_PrintBadSetPrinter);
}

MyError configure_setdriver(const CoreSetDriverArgs *args,
                                    CoreWS& ws)
{
    PDriverWS& psWS = *(PDriverWS *)&ws;
    uint32_t flags = args ? args->r1 : 0;
    psWS.globalusectrld = (flags & 0x1u) ? 0xFFu : 0;
    psWS.globalverbose = (flags & 0x2u) ? 0xFFu : 0;
    psWS.globalaccents = (flags & 0x4u) ? 0xFFu : 0;
    psWS.globallevel2 = (flags & 0x8u) ? 0xFFu : 0;
    return nullptr;
}

MyError configure_vetinfo(SetPDriverInfo& info)
{
    // Nothing to vet.
    UNUSED(info);
    return nullptr;
}

MyError configure_makeerror(PDriverInfo::Features mask,
                            PDriverInfo::Features value,
                            PDriverInfo::Features features,
                            CoreWS& ws)
{
    PDriverInfo::Features mismatch = value ^ features;

    // If configured for colour, ignore colour request mismatch.
    if (!!(features & PDriverInfo::Colour_Colour))
        mismatch &= ~PDriverInfo::Colour_Colour;

    // Ignore colour restriction mismatches.
    mismatch &= ~(PDriverInfo::Features(6));

    // Ignore plot capability mismatches.
    PDriverInfo::Features ignore = PDriverInfo::Plotting_FilledShapes |
                                   PDriverInfo::Plotting_ThickLines |
                                   PDriverInfo::Plotting_OverwritingPossible;
    mismatch &= ~ignore;

    // Ignore transform ability mismatches.
    mismatch &= ~PDriverInfo::Features_ArbitraryTransforms;

    if (!mismatch)
        return nullptr;

    /* Match the assembler's conditional selection of the error token. */
    if (!!(mismatch & PDriverInfo::Colour_Colour))
        return ws.messages.lookupError(ErrorBlock_PrintColourNotConfig, title_string);

    if (!!(mismatch & PDriverInfo::Features_ScreenDumps))
        return ws.messages.lookupError(ErrorBlock_PrintNoScreenDump, title_string);

    if (!!(mismatch & PDriverInfo::Features_InsertIllustration))
        return ws.messages.lookupError(ErrorBlock_PrintNoIncludedFiles, title_string);

    return ws.messages.lookupError(ErrorBlock_PrintBadFeatures, title_string);
}
