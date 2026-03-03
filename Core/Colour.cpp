#include "PDriver.h"
#include "Colour.h"

#include "Constants.h"
#include "Job.h"
#include "OS.h"
#include "Workspace.h"

#include <stdio.h>

extern uint32_t intcolour_readpalette(uint32_t pixval, uint32_t entries);

static const int32_t vduvariableswanted[] = {
    (int32_t)VduExt_GPLFMD,
    (int32_t)VduExt_GFTint,
    (int32_t)VduExt_GFCOL,
    (int32_t)VduExt_GPLBMD,
    (int32_t)VduExt_GBTint,
    (int32_t)VduExt_GBCOL,
    (int32_t)VduExt_Log2BPP,
    (int32_t)VduExt_XEigFactor,
    (int32_t)VduExt_YEigFactor,
    -1
};

/* Routine to work out the RGB value that corresponds to a particular GCOL/tint. */
uint32_t gcol_lookup(uint32_t gcol_tint, const CoreJobWorkspace *core_job_ws) {
    uint32_t lgbpp = (uint32_t)core_job_ws->lgbpp;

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
uint32_t pixval_lookup(uint32_t pixval, const CoreJobWorkspace *core_job_ws) {
    (void)core_job_ws;
    return intcolour_readpalette(pixval, 16);
}

/* Read interesting variables about the current screen mode. */
_kernel_oserror *readcurvduvariables(CoreJobWorkspace *core_job_ws) {
    _kernel_oserror *err = XOS_ReadVduVariables(vduvariableswanted, &core_job_ws->fgmode);
    if (err) {
        return err;
    }

    uint32_t fg_tint = (uint32_t)core_job_ws->fggcol;
    uint32_t fg_col = (uint32_t)core_job_ws->fgrgb;
    core_job_ws->fggcol = (int32_t)(fg_tint | (fg_col << 8));

    uint32_t bg_tint = (uint32_t)core_job_ws->bggcol;
    uint32_t bg_col = (uint32_t)core_job_ws->bgrgb;
    core_job_ws->bggcol = (int32_t)(bg_tint | (bg_col << 8));

    return NULL;
}

static int gcol_lookupcommon(int32_t mode,
                             int32_t gcol_tint,
                             int32_t rgb,
                             uint32_t disabled_mask,
                             uint32_t *rgb_out,
                            CoreJobWorkspace *core_job_ws) {
    uint8_t disabled = core_job_ws->disabled;

    if ((mode & 7) != 0) {
        disabled |= (uint8_t)disabled_colour;
    } else {
        disabled &= (uint8_t)~disabled_colour;
    }
    core_job_ws->disabled = disabled;

    if ((disabled & (uint8_t)~disabled_mask) != 0) {
        return 0;
    }

    uint32_t result;
    if (gcol_tint < 0) {
        result = (uint32_t)rgb;
    } else {
        result = gcol_lookup((uint32_t)gcol_tint, core_job_ws);
    }

    if (rgb_out) {
        *rgb_out = result;
    }
    return 1;
}

int gcol_lookupfgorbg(int want_background,
                      uint32_t disabled_mask,
                      uint32_t *rgb_out,
                    CoreJobWorkspace *core_job_ws) {
    if (want_background) {
        return gcol_lookupbg(disabled_mask, rgb_out, core_job_ws);
    }
    return gcol_lookupfg(disabled_mask, rgb_out, core_job_ws);
}

int gcol_lookupfg(uint32_t disabled_mask,
                  uint32_t *rgb_out,
                CoreJobWorkspace *core_job_ws) {
    return gcol_lookupcommon(core_job_ws->fgmode,
                             core_job_ws->fggcol,
                             core_job_ws->fgrgb,
                             disabled_mask,
                             rgb_out,
                            core_job_ws);
}

int gcol_lookupbg(uint32_t disabled_mask,
                  uint32_t *rgb_out,
                CoreJobWorkspace *core_job_ws) {
    return gcol_lookupcommon(core_job_ws->bgmode,
                             core_job_ws->bggcol,
                             core_job_ws->bgrgb,
                             disabled_mask,
                             rgb_out,
                            core_job_ws);
}
