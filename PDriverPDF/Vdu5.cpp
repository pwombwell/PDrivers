#include "Core/PDriver.h"

#include "Colour.h"
#include "GlobalWS.h"
#include "JobWS.h"
#include "Output.h"
#include "PDriverPDF.h"
#include "Private.h"

#include "Core/Constants.h"
#include "Core/Device.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <string.h>

static uint8_t *vducharsdefined_bytes(JobWS *ps_job_ws)
{
    return (uint8_t *)ps_job_ws->vducharsdefined;
}

static uint8_t *vducharsdefined_base(JobWS *ps_job_ws)
{
    return vducharsdefined_bytes(ps_job_ws) - 4;
}

static int vdu5_glyph_cached(uint8_t ch, JobWS *ps_job_ws)
{
    if (ch < 32u) {
        return 0;
    }
    const uint8_t *base = vducharsdefined_base(ps_job_ws);
    return (base[ch >> 3] & (uint8_t)(1u << (ch & 7u))) != 0u;
}

static void vdu5_mark_glyph_cached(uint8_t ch, JobWS *ps_job_ws)
{
    if (ch < 32u) {
        return;
    }
    uint8_t *base = vducharsdefined_base(ps_job_ws);
    base[ch >> 3] |= (uint8_t)(1u << (ch & 7u));
}

static MyError vdu5_fill_rect(Rect<OS::Unit> rect, Output& output)
{
    if (rect.width() <= 0 || rect.height() <= 0)
        return nullptr;

    MyError err;
    if ((err = output.writeSpace(rect.x0)) != nullptr)
        return err;
    if ((err = output.writeSpace(rect.y0)) != nullptr)
        return err;
    if ((err = output.writeSpace(rect.width())) != nullptr)
        return err;
    if ((err = output.writeSpace(rect.height())) != nullptr)
        return err;

    return output.write("re\nf\n");
}

static MyError vdu5_plotchar(uint8_t ch, Point<OS::Unit> p, CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS *ps_job_ws = (JobWS *)ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    Output output(*ps_job_ws);

    const Size<OS::Unit>& size(core_job_ws->vdu5().charSize());
    if (size.width == 0 || size.height == 0)
        return nullptr;

    const uint8_t *glyph = ps_job_ws->vduchardata[ch];
    MyError err = nullptr;
    if (!vdu5_glyph_cached(ch, ps_job_ws)) {
        uint8_t *block = (uint8_t *)psWS.globaltempws.vdu5Plotting.chardefnblock;
        block[0] = ch;
        err = XOS_Word(0x0A, block);
        if (err) {
            return err;
        }

        for (int row = 0; row < 8; ++row) {
            ps_job_ws->vduchardata[ch][row] = block[8 - row];
        }
        vdu5_mark_glyph_cached(ch, ps_job_ws);
    }

    for (int row = 0; row < 8; ++row) {
        uint8_t bits = glyph[row];
        if (bits == 0) {
            continue;
        }

        Rect<OS::Unit> rect;
        rect.y0 = p.y + (size.height * row) / 8;
        rect.y1 = p.y + (size.height * (row + 1)) / 8;

        if (rect.y1 < rect.y0) {
            OS::Unit t = rect.y0;
            rect.y0 = rect.y1;
            rect.y1 = t;
        }
        if (rect.y1 <= rect.y0)
            continue;

        int col = 0;
        while (col < 8) {
            while (col < 8 && ((bits & (uint8_t)(0x80u >> col)) == 0u)) {
                col++;
            }
            if (col >= 8) {
                break;
            }

            int run_start = col;
            while (col < 8 && ((bits & (uint8_t)(0x80u >> col)) != 0u)) {
                col++;
            }
            int run_end = col;

            rect.x0 = p.x + (size.width * run_start) / 8;
            rect.x1 = p.x + (size.width * run_end) / 8;
            if (rect.x1 < rect.x0) {
                OS::Unit t = rect.x0;
                rect.x0 = rect.x1;
                rect.x1 = t;
            }

            err = vdu5_fill_rect(rect, output);
            if (err)
                return err;
        }
    }

    return nullptr;
}

static MyError vdu5_emptybuffer(uint32_t count,
                                        CoreWS& ws)
{
    MyError err;
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS *ps_job_ws = (JobWS *)ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    Output output(*ps_job_ws);
    if (count == 0)
        return nullptr;

    const Size<OS::Unit>& size(core_job_ws->vdu5().charSize());
    if (size.width == 0 || size.height == 0) {
        core_job_ws->wrch().setTextBufferPos(0);
        return nullptr;
    }

#if PSCoordSpeedUps
    if ((err = ensure_OScoords(output, *ps_job_ws)) != nullptr)
        return err;
    if ((err = colour_ensure(*ps_job_ws)) != nullptr)
        return err;
#endif

    uint8_t *buf = (uint8_t *)core_job_ws->textbuffer;

    Point<OS::Unit> p(ps_job_ws->startofvdu5str);
    Offset<OS::Unit> advance(core_job_ws->vdu5().autoAdvance());

    for (uint32_t i = 0; i < count; ++i) {
        if ((err = vdu5_plotchar(buf[i], p, ws)) != nullptr)
            return err;

        p += advance;
    }

    core_job_ws->wrch().setTextBufferPos(0);

    return nullptr;
}

MyError vdu5_char(uint8_t ch, Point<OS::Unit> p, CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS *ps_job_ws = (JobWS *)ws.currentJob();
    uint32_t pos = core_job_ws->wrch().textBufferPos();
    if (pos == 0)
        ps_job_ws->startofvdu5str = p;

    uint8_t *buf = (uint8_t *)core_job_ws->textbuffer;
    buf[pos] = ch;
    pos++;
    core_job_ws->wrch().setTextBufferPos((uint8_t)pos);

    if (pos >= textbufferlen) {
        return vdu5_emptybuffer(pos, ws);
    }
    return nullptr;
}

MyError vdu5_delete(Point<OS::Unit> p, CoreWS& ws)
{
    MyError err;
    if ((err = vdu5_flush(*ws.currentJob())) != nullptr)
        return err;

    JobWS *ps_job_ws = (JobWS *)ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    Output output(*ps_job_ws);
#if PSCoordSpeedUps
    if ((err = ensure_OScoords(output, *ps_job_ws)) != nullptr)
        return err;
    if ((err = colour_ensure(*ps_job_ws)) != nullptr)
        return err;
#endif

    return vdu5_plotchar(127, p, ws);
}

MyError vdu5_flush(CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    uint8_t count = coreJob.wrch().textBufferPos();
    if (count == 0)
        return nullptr;

    return vdu5_emptybuffer(count, ws);
}

void vdu5_changed(CoreJobWS& coreJob, uint32_t code) {
    JobWS& jobWS = (JobWS&)coreJob;
    if ((code & ~0xFFu) != 0) {
        memset(jobWS.vducharsdefined, 0, sizeof(jobWS.vducharsdefined));
        return;
    }

    uint8_t *base = vducharsdefined_base(&jobWS);
    uint32_t index = code >> 3;
    uint8_t mask = (uint8_t)(1u << (code & 7u));
    base[index] &= (uint8_t)~mask;
}
