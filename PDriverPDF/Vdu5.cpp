#include "Core/PDriver.h"
#include "Vdu5.h"

#include "Colour.h"
#include "GlobalWS.h"
#include "JobWS.h"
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

static _kernel_oserror *vdu5_fill_rect(int32_t x,
                                      int32_t y,
                                      int32_t w,
                                      int32_t h,
                                    PDriverWS& psWS)
{
    if (w <= 0 || h <= 0) {
        return nullptr;
    }

    _kernel_oserror *err = output_numberspace(x, psWS);
    if (err) {
        return err;
    }
    err = output_numberspace(y, psWS);
    if (err) {
        return err;
    }
    err = output_numberspace(w, psWS);
    if (err) {
        return err;
    }
    err = output_numberspace(h, psWS);
    if (err) {
        return err;
    }
    return output_immstring("re\nf\n", psWS);
}

static _kernel_oserror *vdu5_plotchar(uint8_t ch,
                                     int32_t x,
                                     int32_t y,
                                     CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    int32_t size_x = core_job_ws->vdu5().charSize().x.raw();
    int32_t size_y = core_job_ws->vdu5().charSize().y.raw();
    if (size_x == 0 || size_y == 0) {
        return nullptr;
    }

    const uint8_t *glyph = ps_job_ws->vduchardata[ch];
    _kernel_oserror *err = nullptr;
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

        int32_t y0 = y + (int32_t)(((int64_t)row * size_y) / 8);
        int32_t y1 = y + (int32_t)(((int64_t)(row + 1) * size_y) / 8);
        if (y1 < y0) {
            int32_t t = y0;
            y0 = y1;
            y1 = t;
        }
        if (y1 <= y0) {
            continue;
        }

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

            int32_t x0 = x + (int32_t)(((int64_t)run_start * size_x) / 8);
            int32_t x1 = x + (int32_t)(((int64_t)run_end * size_x) / 8);
            if (x1 < x0) {
                int32_t t = x0;
                x0 = x1;
                x1 = t;
            }

            err = vdu5_fill_rect(x0, y0, x1 - x0, y1 - y0, psWS);
            if (err) {
                return err;
            }
        }
    }

    return nullptr;
}

static _kernel_oserror *vdu5_emptybuffer(uint32_t count,
                                        CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    if (count == 0) {
        return nullptr;
    }

    int32_t size_x = core_job_ws->vdu5().charSize().x.raw();
    int32_t size_y = core_job_ws->vdu5().charSize().y.raw();
    if (size_x == 0 || size_y == 0) {
        core_job_ws->wrch().setTextBufferPos(0);
        return nullptr;
    }

#if PSCoordSpeedUps
    _kernel_oserror *err = ensure_OScoords(*ps_job_ws, psWS);
    if (err) {
        return err;
    }
    err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif

    uint8_t *buf = (uint8_t *)core_job_ws->errorbuffer.textbuffer;
    int32_t px = ps_job_ws->startofvdu5str[0];
    int32_t py = ps_job_ws->startofvdu5str[1];
    int32_t advance_x = core_job_ws->vdu5().autoAdvance().x.raw();
    int32_t advance_y = core_job_ws->vdu5().autoAdvance().y.raw();

    for (uint32_t i = 0; i < count; ++i) {
        _kernel_oserror *err = vdu5_plotchar(buf[i], px, py, ws);
        if (err) {
            return err;
        }
        px += advance_x;
        py += advance_y;
    }

    core_job_ws->wrch().setTextBufferPos(0);
    return nullptr;
}

_kernel_oserror *vdu5_char(uint8_t ch,
                          int32_t x,
                          int32_t y,
                          CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    uint32_t pos = core_job_ws->wrch().textBufferPos();
    if (pos == 0) {
        ps_job_ws->startofvdu5str[0] = x;
        ps_job_ws->startofvdu5str[1] = y;
    }

    uint8_t *buf = (uint8_t *)core_job_ws->errorbuffer.textbuffer;
    buf[pos] = ch;
    pos++;
    core_job_ws->wrch().setTextBufferPos((uint8_t)pos);

    if (pos >= textbufferlen) {
        return vdu5_emptybuffer(pos, ws);
    }
    return nullptr;
}

_kernel_oserror *vdu5_delete(int32_t x,
                            int32_t y,
                            CoreWS& ws)
{
    _kernel_oserror *err = vdu5_flush(ws);
    if (err) {
        return err;
    }

    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSCoordSpeedUps
    err = ensure_OScoords(*ps_job_ws, psWS);
    if (err) {
        return err;
    }
    err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif

    return vdu5_plotchar(127, x, y, ws);
}

_kernel_oserror *vdu5_flush(CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    uint8_t count = core_job_ws->wrch().textBufferPos();
    if (count == 0) {
        return nullptr;
    }
    return vdu5_emptybuffer(count, ws);
}

void vdu5_changed(CoreWS& ws, uint32_t code) {
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    if ((code & ~0xFFu) != 0) {
        memset(ps_job_ws->vducharsdefined, 0, sizeof(ps_job_ws->vducharsdefined));
        return;
    }

    uint8_t *base = vducharsdefined_base(ps_job_ws);
    uint32_t index = code >> 3;
    uint8_t mask = (uint8_t)(1u << (code & 7u));
    base[index] &= (uint8_t)~mask;
}
