#include "PDriver.h"
#include "Colour.h"

#include "Constants.h"
#include "Job.h"
#include "OS.h"
#include "Workspace.h"

#include <stdio.h>

extern uint32_t intcolour_readpalette(uint32_t pixval, uint32_t entries);

/* Routine to work out the RGB value that corresponds to a particular GCOL/tint. */
uint32_t gcol_lookup(uint32_t gcol_tint, const CoreJobWS& jobWS)
{
    uint32_t lgbpp = (uint32_t)jobWS.screenVars.lgbpp;

#if Medusa
    if (lgbpp == 4u || lgbpp == 5u) {
        uint32_t gcol = gcol_tint >> 8;
        uint32_t tint = (gcol_tint >> 6) & 3u;

        uint32_t r = gcol & 0x0003u;
        r = tint | (r << 2);
        uint32_t rgb = r << (15 - 4);

        uint32_t g = gcol & 0x0030u;
        g = tint | g;
        rgb |= g << (23 - 4);

        uint32_t b = gcol & 0x0300u;
        b = tint | (b >> 2);
        rgb |= b << (31 - 4);

        rgb |= rgb >> 4;
        return rgb;
    }
#endif

    uint32_t pixval;
    if (lgbpp != 3u) {
        pixval = gcol_tint >> 8;
    } else {
        uint32_t r1 = gcol_tint >> 6;
        uint32_t r0 = r1 & 0x87u;
        uint32_t r2 = r1 & 0x38u;
        r0 |= (r2 << 1);
        r2 = r1 & 0x40u;
        r0 |= (r2 >> 3);
        pixval = r0;
    }

    return intcolour_readpalette(pixval, 16);
}

/* Lookup the RGB value for a pixel value in bits 0-7. */
uint32_t pixval_lookup(uint32_t pixval, const CoreJobWS& jobWS)
{
    return intcolour_readpalette(pixval, 16);
}

static int gcol_lookupcommon(int32_t mode,
                             int32_t gcol_tint,
                             int32_t rgb,
                             uint32_t disabled_mask,
                             uint32_t *rgb_out,
                            CoreJobWS& jobWS)
{
    uint8_t disabled = jobWS.disabled;

    if ((mode & 7) != 0) {
        disabled |= (uint8_t)disabled_colour;
    } else {
        disabled &= (uint8_t)~disabled_colour;
    }
    jobWS.disabled = disabled;

    if ((disabled & (uint8_t)~disabled_mask) != 0) {
        return 0;
    }

    uint32_t result;
    if (gcol_tint < 0) {
        result = (uint32_t)rgb;
    } else {
        result = gcol_lookup((uint32_t)gcol_tint, jobWS);
    }

    if (rgb_out) {
        *rgb_out = result;
    }
    return 1;
}

int gcol_lookupfgorbg(int want_background,
                      uint32_t disabled_mask,
                      uint32_t *rgb_out,
                    CoreJobWS& jobWS)
{
    if (want_background) {
        return gcol_lookupbg(disabled_mask, rgb_out, jobWS);
    }
    return gcol_lookupfg(disabled_mask, rgb_out, jobWS);
}

int gcol_lookupfg(uint32_t disabled_mask,
                  uint32_t *rgb_out,
                CoreJobWS& jobWS)
{
    return gcol_lookupcommon(jobWS.screenVars.fgmode,
                             jobWS.screenVars.fggcol,
                             jobWS.screenVars.fgrgb,
                             disabled_mask,
                             rgb_out,
                            jobWS);
}

int gcol_lookupbg(uint32_t disabled_mask,
                  uint32_t *rgb_out,
                CoreJobWS& jobWS)
{
    return gcol_lookupcommon(jobWS.screenVars.bgmode,
                             jobWS.screenVars.bggcol,
                             jobWS.screenVars.bgrgb,
                             disabled_mask,
                             rgb_out,
                            jobWS);
}
