#include "PDriver.h"
#include "ScreenVars.h"

#include "RLib/OS.h"

static const OS::VDUVar wanted[] = {
    OS::VduExt_GFTint,      // Graphics foreground tint
    OS::VduExt_GPLFMD,      // GCOL action for foreground col
    OS::VduExt_GFCOL,       // Graphics foreground col
    OS::VduExt_GPLBMD,      // GCOL action for background col
    OS::VduExt_GBTint,      // Graphics background tint
    OS::VduExt_GBCOL,       // Graphics background col
    OS::VduExt_Log2BPP,     // log2(bpp). ie. log2(log2(cols))
    OS::VduExt_XEigFactor,  // Conversion factor between OS units and pixels
    OS::VduExt_YEigFactor,  // Conversion factor between OS units and pixels
    OS::VduExt_EndList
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
