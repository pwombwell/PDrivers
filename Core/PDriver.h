#ifndef CORE_PDRIVER_H
#define CORE_PDRIVER_H

// These are at the top so all files can use uint32_t and size_t.
#include <stddef.h>
#include <stdint.h>

#include "Config.h"
#include "Constants.h"
#include "OS.h"

#include "RLib/RLib.h"
#include "RLib/Geometry/Point.h"
#include "RLibX/OS.h"
#include "RLibX/Utils/EnumBitmaskOps.h"

// Norcroft can't do "using riscos::Geometry::Point;" yet.
using namespace riscos::Geometry;

// Represents the PDriver_SetInfo registers.
struct PDriverInfo {
    PDriverInfo()
        : pixelResX(0)
        , pixelResY(0)
        , features((Features)0)
        , printerName(nullptr)
        , htoneResX(0)
        , htoneResY(0)
        , printer(nullptr)
    {
    }
    PDriverInfo(const PDriverInfo& rhs);
    
    enum Features {
        Colour_Greys             = 0, // arbitrary grey levels
        Colour_Colour            = 1, // arbitrary colours
        Colour_FixedRangeColour  = 3, // fixed colour range - not very likely
        Colour_BlackAndWhite     = 4, // black and white
        Colour_PrimaryColours    = 5, // eight primary colours
        Colour_FiniteColourSet   = 7, // finite colour range - for instance XY plotter

        Plotting_FilledShapes        = 1u<<8,  // set => no   clear => yes
        Plotting_ThickLines          = 1u<<9,  // set => no   clear => yes
        Plotting_OverwritingPossible = 1u<<10, // set => no   clear => yes
        Plotting_TransformedSprites  = 1u<<11, // set => yes  clear => no
        Plotting_TransformedFonts    = 1u<<12, // set => yes  clear => no
        Plotting_DrawPageFlags       = 1u<<13, // set = PDriver_DrawPage has flags byte in R0, clear = not

        Features_ScreenDumps         = 1u<<24, // set => yes  clear => no
        Features_ArbitraryTransforms = 1u<<25, // set => yes  clear => no
        Features_InsertIllustration  = 1u<<26, // set => yes  clear => no
        Features_MiscOp              = 1u<<27, // set => yes  clear => no
        Features_SetDevice           = 1u<<28, // set => yes  clear => no
        Features_DeclareFont         = 1u<<29, // set => yes  clear => no

        Mask_Colour          = 0xFFu<<0,
        Mask_Plotting        = 0xFFu<<8,
        Mask_Reserved        = 0xFFu<<16,
        Mask_Features        = 0xFFu<<24
    };

    // Pixel resolution of printer (pixels/inch).
    uint32_t    pixelResX;
    uint32_t    pixelResY;

    Features    features;

    // Printer name.
    char*       printerName;

    // Halfone resolution (repeats/inch). If no halftoning is to be done,
    // these should equal pixelRes above.
    uint32_t    htoneResX;
    uint32_t    htoneResY;

    // Pointer to printer block.
    char*       printer;
};
DEFINE_ENUM_BITWISE_OPERATORS(PDriverInfo::Features);

// Represents the PDriver_PageSize registers.
struct PDriverPageSize {
    Size<OS::Millipoint> size;
    Rect<OS::Millipoint> rect;
};

#endif
