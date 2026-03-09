#include "Core/PDriver.h"
#include "Vdu5.h"

#include "Colour.h"
#include "GlobalWS.h"
#include "JobWS.h"
#include "PDriverPS.h"
#include "Private.h"

#include "Core/Constants.h"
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

static _kernel_oserror *vdu5_define(uint8_t ch,
                                   JobWS& jobWS,
                                   PDriverWS& psWS)
{
    if (ch == 127) {
        return nullptr;
    }

    _kernel_oserror *err = output_numberspace(ch, psWS);
    if (err) {
        return err;
    }
    err = output_immstring("DC ", psWS);
    if (err) {
        return err;
    }

    uint8_t *block = (uint8_t *)psWS.globaltempws.vdu5Plotting.chardefnblock;
    block[0] = ch;
    err = XOS_Word(0x0A, block);
    if (err) {
        return err;
    }

    for (int i = 8; i >= 1; --i) {
        err = output_hexbyte(block[i], psWS);
        if (err) {
            return err;
        }
    }
    err = output_immstring("\n", psWS);
    if (err) {
        return err;
    }

    uint8_t *base = vducharsdefined_base(&jobWS);
    uint32_t index = ch >> 3;
    uint8_t mask = (uint8_t)(1u << (ch & 7u));
    base[index] |= mask;
    return nullptr;
}

static _kernel_oserror *vdu5_emptybuffer(uint32_t count,
                                        CoreWS& ws)
{
    if (count == 0) {
        return nullptr;
    }

    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
    int32_t size_x = core_job_ws->vdu5().charSize().x.raw();
    int32_t size_y = core_job_ws->vdu5().charSize().y.raw();
    _kernel_oserror *err = nullptr;
    if (size_x == 0 || size_y == 0) {
        core_job_ws->wrch().setTextBufferPos(0);
        return nullptr;
    }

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

    uint8_t *buf = (uint8_t *)core_job_ws->errorbuffer.textbuffer;
    uint8_t *base = vducharsdefined_base(ps_job_ws);

    for (uint32_t i = 0; i < count; ++i) {
        uint8_t ch = buf[i];
        uint32_t index = ch >> 3;
        uint8_t mask = (uint8_t)(1u << (ch & 7u));
        if ((base[index] & mask) != 0) {
            continue;
        }
        _kernel_oserror *define_err = vdu5_define(ch, *ps_job_ws, psWS);
        if (define_err) {
            return define_err;
        }
    }

    err = output_PSstring(buf, count, psWS);
    if (err) {
        return err;
    }

    err = output_coordpair(ps_job_ws->startofvdu5str[0],
                           ps_job_ws->startofvdu5str[1], psWS);
    if (err) {
        return err;
    }
    err = output_coordpair(size_x, size_y, psWS);
    if (err) {
        return err;
    }
    err = output_coordpair(core_job_ws->vdu5().autoAdvance().x.raw(),
                           core_job_ws->vdu5().autoAdvance().y.raw(), psWS);
    if (err) {
        return err;
    }
    err = output_immstring("V\n", psWS);
    if (err) {
        return err;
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
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
    _kernel_oserror *err = nullptr;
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

    err = output_immstring("(\\177) ", psWS);
    if (err) {
        return err;
    }
    err = output_coordpair(x, y, psWS);
    if (err) {
        return err;
    }
    err = output_coordpair(core_job_ws->vdu5().charSize().x.raw(),
                           core_job_ws->vdu5().charSize().y.raw(), psWS);
    if (err) {
        return err;
    }
    return output_immstring("0 0 V\n", psWS);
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
