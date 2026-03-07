#include "Core/PDriver.h"
#include "Colour.h"

#include "PDriverPS.h"
#define PDRIVERPS_PRIVATE_NO_COMPAT_MACROS
#include "Private.h"

#include "Core/ColourUtils.h"
#include "Core/Job.h"
#include "Core/Workspace.h"

#include <stddef.h>

static _kernel_oserror *emit_grey(uint8_t grey,
                                  PDriverWS& ws)
{
    _kernel_oserror *err = output_numberspace((int32_t)grey, ws);
    if (err) {
        return err;
    }
    return output_immstring("G ", ws);
}

static _kernel_oserror *emit_rgb(uint32_t bbGGRR00,
                                 PDriverWS& ws)
{
    _kernel_oserror *err = output_rgbvalue(bbGGRR00, ws);
    if (err) {
        return err;
    }
    return output_immstring("C ", ws);
}

_kernel_oserror *colour_setrealrgb(uint32_t bbGGRR00, CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS& jobWS = (JobWS&)*core_job_ws;
    PDriverWS& psWS = (PDriverWS&)ws;
    
#if PSCoordSpeedUps
    (void)psWS;
    jobWS.realcolour = bbGGRR00;
    return nullptr;
#else
    uint32_t *colptr = (uint32_t *)(uintptr_t)jobWS.currentcolptr;
    if (colptr == nullptr) {
        return nullptr;
    }

    if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) == 0u) {
        uint8_t grey = ColourUtils_rgbtogrey(bbGGRR00);
        if (*colptr == (uint32_t)grey) {
            return nullptr;
        }
        *colptr = (uint32_t)grey;
        return emit_grey(grey, psWS);
    }

    bbGGRR00 &= ~0xFFu;
    if (*colptr == bbGGRR00) {
        return nullptr;
    }
    *colptr = bbGGRR00;
    return emit_rgb(bbGGRR00, psWS);
#endif
}

_kernel_oserror *colour_ensure(CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS& jobWS = (JobWS&)*core_job_ws;
    PDriverWS& psWS = (PDriverWS&)ws;

#if PSCoordSpeedUps
    uint32_t rgb = jobWS.realcolour;
    uint32_t *colptr = (uint32_t *)(uintptr_t)jobWS.currentcolptr;
    if (colptr == nullptr) {
        return nullptr;
    }

    if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) == 0u) {
        uint8_t grey = ColourUtils_rgbtogrey(rgb);
        if (*colptr == (uint32_t)grey) {
            return nullptr;
        }
        *colptr = (uint32_t)grey;
        return emit_grey(grey, psWS);
    }

    rgb &= ~0xFFu;
    if (*colptr == rgb) {
        return nullptr;
    }
    *colptr = rgb;
    return emit_rgb(rgb, psWS);
#else
    (void)jobWS;
    (void)psWS;
    return nullptr;
#endif
}

uint8_t colour_rgbtopixval(uint32_t bbGGRR00, CoreWS& ws) {
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS& jobWS = (JobWS&)*core_job_ws;
    if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) == 0) {
        return ColourUtils_rgbtogrey(bbGGRR00);
    }

    bbGGRR00 &= ~0xFFu;
    uint32_t *table = jobWS.getPixelValuesTable();
    int32_t empty = -1;

    for (int32_t idx = 255; idx >= 0; --idx) {
        uint32_t entry = table[idx];
        if (entry == bbGGRR00) {
            return (uint8_t)idx;
        }
        if ((entry & 0xFFu) != 0u) {
            empty = idx;
        }
    }

    if (empty >= 0) {
        table[empty] = bbGGRR00;
        return (uint8_t)empty;
    }

    uint32_t green = (bbGGRR00 >> 16) & 0xFF;
    uint32_t red = (bbGGRR00 >> 8) & 0xFF;
    uint32_t blue = (bbGGRR00 >> 24) & 0xFF;

    uint32_t best_dist = 0xFFFFFFFFu;
    uint32_t best_idx = 0;

    for (int32_t idx = 255; idx >= 0; --idx) {
        uint32_t entry = table[idx];
        uint32_t eg = (entry >> 16) & 0xFF;
        uint32_t er = (entry >> 8) & 0xFF;
        uint32_t eb = (entry >> 24) & 0xFF;

        uint32_t dg = (eg > green) ? (eg - green) : (green - eg);
        uint32_t db = (eb > blue) ? (eb - blue) : (blue - eb);
        uint32_t dr = (er > red) ? (er - red) : (red - er);

        uint32_t dist = 3u * dg * dg + db * db + 2u * dr * dr;
        if (dist < best_dist) {
            best_dist = dist;
            best_idx = (uint32_t)idx;
        }
    }

    return (uint8_t)best_idx;
}

void colour_rgbtopixvalwide(uint32_t bbGGRR00,
                            uint32_t *value_out,
                            uint32_t *bytes_out,
                            CoreWS& ws) {
    if (value_out) {
        *value_out = colour_rgbtopixval(bbGGRR00, ws);
    }
    if (bytes_out) {
        *bytes_out = 1;
    }
}
