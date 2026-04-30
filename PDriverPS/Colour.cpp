#include "Core/PDriver.h"
#include "Colour.h"

#include "Output.h"
#include "PDriverPS.h"
#define PDRIVERPS_PRIVATE_NO_COMPAT_MACROS
#include "Private.h"

#include "Core/ColourUtils.h"
#include "Core/Job.h"
#include "Core/Workspace.h"

#include <stddef.h>

static MyError emit_grey(uint8_t grey,
                         Output& output)
{
    MyError err = output.write((int32_t)grey);
    if (err) {
        return err;
    }

    return output.write(" G ");
}

static MyError emit_rgb(uint32_t bbGGRR00,
                        Output& output)
{
    MyError err = output_rgbvalue(bbGGRR00, output);
    if (err) {
        return err;
    }

    return output.write(" C ");
}

MyError colour_setrealrgb(uint32_t bbGGRR00, CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    JobWS& jobWS = (JobWS&)coreJob;
    PDriverWS& psWS = (PDriverWS&)ws;

#if PSCoordSpeedUps
    (void)psWS;
    jobWS.realcolour = bbGGRR00;
    return nullptr;
#else
    GraphicsContext& ctx = jobWS.m_context.current();
    Output& output(jobWS.output());

    if ((coreJob.info.features & PDriverInfo::Colour_Colour) == 0u) {
        uint8_t grey = ColourUtils_rgbtogrey(bbGGRR00);
        if (ctx.m_colour == (uint32_t)grey) {
            return nullptr;
        }
        ctx.m_colour = (uint32_t)grey;
        return emit_grey(grey, output);
    }

    bbGGRR00 &= ~0xFFu;
    if (ctx.m_colour == bbGGRR00) {
        return nullptr;
    }
    ctx.m_colour = bbGGRR00;
    return emit_rgb(bbGGRR00, output);
#endif
}

MyError colour_ensure(JobWS& job)
{
#if PSCoordSpeedUps
    uint32_t rgb = job.realcolour;
    GraphicsContext& ctx = job.m_context.current();
    Output& output(job.output());

    if (!(job.info.features() & PDriverInfo::Colour_Colour)) {
        uint8_t grey = ColourUtils_rgbtogrey(rgb);
        if (ctx.m_colour == (uint32_t)grey) {
            return nullptr;
        }
        ctx.m_colour = (uint32_t)grey;
        return emit_grey(grey, output);
    }

    rgb &= ~0xFFu;
    if (ctx.m_colour == rgb) {
        return nullptr;
    }
    ctx.m_colour = rgb;
    return emit_rgb(rgb, output);
#else
    return nullptr;
#endif
}

uint8_t colour_rgbtopixval(uint32_t bbGGRR00, CoreJobWS& coreJob)
{
    if (!coreJob.info.isColour())
        return ColourUtils_rgbtogrey(bbGGRR00);

    ColourJob& colourJob = toColourJob(toJobWS(coreJob));
    return colourJob.rgbToPixelValue(bbGGRR00);
}

void colour_rgbtopixvalwide(uint32_t bbGGRR00,
                            uint32_t& value,
                            uint8_t& bytes,
                            CoreJobWS& coreJob)
{
    // PS pixel values are always 1 byte
    value = colour_rgbtopixval(bbGGRR00, coreJob);
    bytes = 1;
}
