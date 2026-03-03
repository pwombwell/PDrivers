#ifndef CORE_PDRIVER_H
#define CORE_PDRIVER_H

// These are at the top so all files can use uint32_t and size_t.
#include <stddef.h>
#include <stdint.h>

#include "Config.h"
#include "Constants.h"
#include "OS.h"

#include "RLib/RLib.h"


// Represents the PDriver_SetInfo registers.
struct PDriverInfo {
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
    const char* printerName;

    // Halfone resolution (repeats/inch). If no halftoning is to be done,
    // these should equal pixelRes above.
    uint32_t    htoneResX;
    uint32_t    htoneResY;

    // Pointer to printer block.
    void*       printer;
};

#if 0
PDriverSet_PS_UseCtrlD          * 1 :SHL: 0     ; Tell PS driver to send a control D
PDriverSet_PS_Verbose           * 1 :SHL: 1     ; Tell PS driver to send font prologue from a file

PDriverSet_PS_PreviewShift      * 24            ; Left shift required on preview resolution
PDriverSet_PS_PreviewMask       * &FF000000     ; Mask to get the preview resolution in or out of the Set word

PDriverMiscOp_PS_Font           * 1             ; These are types of PostScript resource
PDriverMiscOp_PS_File           * 2             ; as seen in DSC 3.00.
PDriverMiscOp_PS_ProcSet        * 3
PDriverMiscOp_PS_Pattern        * 4
PDriverMiscOp_PS_Form           * 5
PDriverMiscOp_PS_Encoding       * 6

; The following are NOT official PostScript resource types
PDriverMiscOp_PS_DF		* 40		; DF is for the DocumentFonts list
PDriverMiscOp_PS_DSF		* 41		; DSF is for the DocumentSuppliedFonts
#endif

#if 0
PDriverMiscOp_AddFont           * 0
PDriverMiscOp_RemoveFonts       * 1
PDriverMiscOp_ListFonts         * 2
#endif

// Represents the PDriver_PageSize registers.
struct PDriverPageSize {
    uint32_t width;
    uint32_t height;
    uint32_t leftX;
    uint32_t bottomY;
    uint32_t rightX;
    uint32_t topY;
};

// Usually relative to the bottom left of the current rectangle.
// 180dpi. 
struct OSUnitCoords {
    uint32_t x, y;
};

struct Scaling {
    int32_t magX, magY;
    int32_t divX, divY;
};

#endif
