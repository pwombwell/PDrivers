#include "PDriverPS/Colour.h"

#include <stddef.h>

#include "PDriverPS/PDriverPS.h"
#define PDRIVERPS_PRIVATE_NO_COMPAT_MACROS
#include "PDriverPS/Private.h"

uint8_t colour_rgbtogrey(uint32_t bbGGRR00) {
    uint32_t green = (bbGGRR00 >> 16) & 0xFF;
    uint32_t red = (bbGGRR00 >> 8) & 0xFF;
    uint32_t blue = (bbGGRR00 >> 24) & 0xFF;

    uint32_t x = 77u * red + 150u * green + 28u * blue;
    x += 0x7F;
    x = x + (x << 8) + 0x100;
    return (uint8_t)((x >> 16) & 0xFF);
}

static _kernel_oserror *emit_grey(uint8_t grey,
                                  PDriverPSGlobalWorkspace *ps_ws)
{
    _kernel_oserror *err = output_numberspace((int32_t)grey, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("G ", ps_ws);
}

static _kernel_oserror *emit_rgb(uint32_t bbGGRR00,
                                 PDriverPSGlobalWorkspace *ps_ws)
{
    _kernel_oserror *err = output_rgbvalue(bbGGRR00, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("C ", ps_ws);
}

_kernel_oserror *colour_setrealrgb(uint32_t bbGGRR00, CoreGlobalWorkspace *core_ws)
{
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    
#if PSCoordSpeedUps
    (void)ps_ws;
    ps_job_ws->realcolour = bbGGRR00;
    return NULL;
#else
    uint32_t *colptr = (uint32_t *)(uintptr_t)ps_job_ws->currentcolptr;
    if (colptr == NULL) {
        return NULL;
    }

    if ((core_job_ws->info_features & 1u) == 0u) {
        uint8_t grey = colour_rgbtogrey(bbGGRR00);
        if (*colptr == (uint32_t)grey) {
            return NULL;
        }
        *colptr = (uint32_t)grey;
        return emit_grey(grey, ps_ws);
    }

    bbGGRR00 &= ~0xFFu;
    if (*colptr == bbGGRR00) {
        return NULL;
    }
    *colptr = bbGGRR00;
    return emit_rgb(bbGGRR00, ps_ws);
#endif
}

_kernel_oserror *colour_ensure(CoreGlobalWorkspace *core_ws)
{
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;

#if PSCoordSpeedUps
    uint32_t rgb = ps_job_ws->realcolour;
    uint32_t *colptr = (uint32_t *)(uintptr_t)ps_job_ws->currentcolptr;
    if (colptr == NULL) {
        return NULL;
    }

    if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) == 0u) {
        uint8_t grey = colour_rgbtogrey(rgb);
        if (*colptr == (uint32_t)grey) {
            return NULL;
        }
        *colptr = (uint32_t)grey;
        return emit_grey(grey, ps_ws);
    }

    rgb &= ~0xFFu;
    if (*colptr == rgb) {
        return NULL;
    }
    *colptr = rgb;
    return emit_rgb(rgb, ps_ws);
#else
    (void)ps_job_ws;
    (void)ps_ws;
    return NULL;
#endif
}

uint8_t colour_rgbtopixval(uint32_t bbGGRR00, CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) == 0) {
        return colour_rgbtogrey(bbGGRR00);
    }

    bbGGRR00 &= ~0xFFu;
    uint32_t *table = ps_job_ws->pixelvalues;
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
                        CoreGlobalWorkspace *core_ws) {
    if (value_out) {
        *value_out = colour_rgbtopixval(bbGGRR00, core_ws);
    }
    if (bytes_out) {
        *bytes_out = 1;
    }
}
