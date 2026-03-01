#include "PDriverPDF/Colour.h"

#include <stddef.h>

#include "PDriverPDF/PDriverPDF.h"
#define PDRIVERPDF_PRIVATE_NO_COMPAT_MACROS
#include "PDriverPDF/Private.h"

uint8_t colour_rgbtogrey(uint32_t bbGGRR00) {
    uint32_t green = (bbGGRR00 >> 16) & 0xFF;
    uint32_t red = (bbGGRR00 >> 8) & 0xFF;
    uint32_t blue = (bbGGRR00 >> 24) & 0xFF;

    uint32_t x = 77u * red + 150u * green + 28u * blue;
    x += 0x7F;
    x = x + (x << 8) + 0x100;
    return (uint8_t)((x >> 16) & 0xFF);
}

static _kernel_oserror *pdf_output_rgb_component(PDriverPDFGlobalWorkspace *ps_ws,
                                                uint8_t value) {
    if (value == 255) {
        return output_immstring("1", ps_ws);
    }

    uint32_t scaled = (uint32_t)value * 1000u + 127u;
    scaled /= 255u;

    char buf[6];
    buf[0] = '0';
    buf[1] = '.';
    buf[2] = (char)('0' + (scaled / 100u) % 10u);
    buf[3] = (char)('0' + (scaled / 10u) % 10u);
    buf[4] = (char)('0' + (scaled % 10u));
    buf[5] = '\0';
    return output_immstring(buf, ps_ws);
}

static _kernel_oserror *emit_grey(uint8_t grey,
                                 PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = pdf_output_rgb_component(ps_ws, grey);
    if (err) {
        return err;
    }
    err = output_immstring(" G\n", ps_ws);
    if (err) {
        return err;
    }
    err = pdf_output_rgb_component(ps_ws, grey);
    if (err) {
        return err;
    }
    return output_immstring(" g\n", ps_ws);
}

static _kernel_oserror *emit_rgb(uint32_t bbGGRR00, PDriverPDFGlobalWorkspace *ps_ws) {
    uint8_t red = (uint8_t)((bbGGRR00 >> 8) & 0xFF);
    uint8_t green = (uint8_t)((bbGGRR00 >> 16) & 0xFF);
    uint8_t blue = (uint8_t)((bbGGRR00 >> 24) & 0xFF);

    _kernel_oserror *err = pdf_output_rgb_component(ps_ws, red);
    if (err) {
        return err;
    }
    err = output_character(' ', ps_ws);
    if (err) {
        return err;
    }
    err = pdf_output_rgb_component(ps_ws, green);
    if (err) {
        return err;
    }
    err = output_character(' ', ps_ws);
    if (err) {
        return err;
    }
    err = pdf_output_rgb_component(ps_ws, blue);
    if (err) {
        return err;
    }
    err = output_immstring(" RG\n", ps_ws);
    if (err) {
        return err;
    }

    err = pdf_output_rgb_component(ps_ws, red);
    if (err) {
        return err;
    }
    err = output_character(' ', ps_ws);
    if (err) {
        return err;
    }
    err = pdf_output_rgb_component(ps_ws, green);
    if (err) {
        return err;
    }
    err = output_character(' ', ps_ws);
    if (err) {
        return err;
    }
    err = pdf_output_rgb_component(ps_ws, blue);
    if (err) {
        return err;
    }
    return output_immstring(" rg\n", ps_ws);
}

_kernel_oserror *colour_setrealrgb(uint32_t bbGGRR00, CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;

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

_kernel_oserror *colour_ensure(CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;

#if PSCoordSpeedUps
    uint32_t rgb = ps_job_ws->realcolour;
    uint32_t *colptr = (uint32_t *)(uintptr_t)ps_job_ws->currentcolptr;
    if (colptr == NULL) {
        return NULL;
    }

    if ((core_job_ws->info.features & 1u) == 0u) {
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
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    if ((core_job_ws->info.features & 1u) == 0u) {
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

void colour_rgbtopixvalwide(CoreGlobalWorkspace *core_ws,
                            uint32_t bbGGRR00,
                            uint32_t *value_out,
                            uint32_t *bytes_out) {
    if (value_out) {
        *value_out = colour_rgbtopixval(bbGGRR00, core_ws);
    }
    if (bytes_out) {
        *bytes_out = 1;
    }
}
