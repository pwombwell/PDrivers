#include "Core/PDriver.h"
#include "Colour.h"

#include "GlobalWS.h"
#include "JobWS.h"
#include "Output.h"
#include "Private.h"

#include "Core/ColourUtils.h"

#include <stddef.h>


MyError colour_setrealrgb(uint32_t bbGGRR00, CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*core_job_ws;
    PDriverWS& psWS = *(PDriverWS *)&ws;

#if PSCoordSpeedUps
    jobWS.realcolour = bbGGRR00;
    return nullptr;
#else
    Output output(ws);
    GraphicsContext& ctx = jobWS.m_context.current();

    if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) == 0u) {
        uint8_t grey = ColourUtils_rgbtogrey(bbGGRR00);
        if (ctx.m_colour == (uint32_t)grey) {
            return nullptr;
        }
        ctx.m_colour = (uint32_t)grey;
        return output.writeGrey(grey);
    }

    bbGGRR00 &= ~0xFFu;
    if (ctx.m_colour == bbGGRR00) {
        return nullptr;
    }
    ctx.m_colour = bbGGRR00;
    return output.writeRGB(bbGGRR00);
#endif
}

MyError colour_ensure(CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*core_job_ws;
    PDriverWS& psWS = *(PDriverWS *)&ws;

    Output output(jobWS);

#if PSCoordSpeedUps
    uint32_t rgb = jobWS.realcolour;
    GraphicsContext& ctx = jobWS.m_context.current();

    if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) == 0u) {
        uint8_t grey = ColourUtils_rgbtogrey(rgb);
        if (ctx.m_colour == (uint32_t)grey) {
            return nullptr;
        }
        ctx.m_colour = (uint32_t)grey;
        return output.writeGrey(grey);
    }

    rgb &= ~0xFFu;
    if (ctx.m_colour == rgb) {
        return nullptr;
    }
    ctx.m_colour = rgb;
    return output.writeRGB(rgb);
#else
    return nullptr;
#endif
}

uint8_t colour_rgbtopixval(uint32_t bbGGRR00, CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) == 0u) {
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
                            CoreWS& ws)
{
    if (value_out) {
        *value_out = colour_rgbtopixval(bbGGRR00, ws);
    }
    if (bytes_out) {
        *bytes_out = 1;
    }
}
