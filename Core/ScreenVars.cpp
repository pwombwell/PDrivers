#include "PDriver.h"
#include "ScreenVars.h"

#include "RLib/OS.h"

static const OS::VDUVar wanted[] = {
    OS::VDUVar_GPLFMD,      // GCOL action for foreground col
    OS::VDUVar_GFTint,      // Graphics foreground tint
    OS::VDUVar_GFCOL,       // Graphics foreground col
    OS::VDUVar_GPLBMD,      // GCOL action for background col
    OS::VDUVar_GBTint,      // Graphics background tint
    OS::VDUVar_GBCOL,       // Graphics background col
    OS::VDUVar_Log2BPP,     // log2(bpp). ie. log2(log2(cols))
    OS::VDUVar_XEigFactor,  // Conversion factor between OS units and pixels
    OS::VDUVar_YEigFactor,  // Conversion factor between OS units and pixels
    OS::VDUVar_EndList
};

_kernel_oserror* ScreenVars::readForCurrentMode()
{
    _kernel_oserror* err;

    int* out = (int*)&fgmode;
    if ((err = OS::xreadVduVariables(wanted, out)) != nullptr)
        return err;

    combineFgWithTint();
    combineBgWithTint();

    return nullptr;
}

void ScreenVars::combineFgWithTint()
{
    // Combine foreground GCOL and TINT into a single word
    fggcol = fggcol | (fgrgb << 8);
}

void ScreenVars::combineBgWithTint()
{
    // Combine background GCOL and TINT into a single word
    bggcol = bggcol | (bgrgb << 8);
}
