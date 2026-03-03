#include "Core/PDriver.h"
#include "Vdu5.h"

#include "Colour.h"
#include "PDriverPS.h"
#include "Private.h"

#include "Core/Constants.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <string.h>

static uint8_t *vducharsdefined_bytes(PDriverPSJobWorkspace *ps_job_ws) {
    return (uint8_t *)ps_job_ws->vducharsdefined;
}

static uint8_t *vducharsdefined_base(PDriverPSJobWorkspace *ps_job_ws) {
    return vducharsdefined_bytes(ps_job_ws) - 4;
}

static _kernel_oserror *vdu5_define(uint8_t ch,
                                   PDriverPSJobWorkspace *ps_job_ws,
                                   PDriverPSGlobalWorkspace *ps_ws) {
    if (ch == 127) {
        return NULL;
    }

    _kernel_oserror *err = output_numberspace(ch, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("DC ", ps_ws);
    if (err) {
        return err;
    }

    uint8_t *block = (uint8_t *)ps_ws->globaltempws.vdu5Plotting.chardefnblock;
    block[0] = ch;
    err = XOS_Word(0x0A, block);
    if (err) {
        return err;
    }

    for (int i = 8; i >= 1; --i) {
        err = output_hexbyte(block[i], ps_ws);
        if (err) {
            return err;
        }
    }
    err = output_immstring("\n", ps_ws);
    if (err) {
        return err;
    }

    uint8_t *base = vducharsdefined_base(ps_job_ws);
    uint32_t index = ch >> 3;
    uint8_t mask = (uint8_t)(1u << (ch & 7u));
    base[index] |= mask;
    return NULL;
}

static _kernel_oserror *vdu5_emptybuffer(uint32_t count,
                                        CoreGlobalWorkspace *core_ws) {
    if (count == 0) {
        return NULL;
    }

    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    int32_t size_x = core_job_ws->vdu5charsize[0];
    int32_t size_y = core_job_ws->vdu5charsize[1];
    _kernel_oserror *err = NULL;
    if (size_x == 0 || size_y == 0) {
        core_job_ws->textbufferpos = 0;
        return NULL;
    }

#if PSCoordSpeedUps
    err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
    err = colour_ensure(core_ws);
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
        _kernel_oserror *define_err = vdu5_define(ch, ps_job_ws, ps_ws);
        if (define_err) {
            return define_err;
        }
    }

    err = output_PSstring(buf, count, ps_ws);
    if (err) {
        return err;
    }

    err = output_coordpair(ps_job_ws->startofvdu5str[0],
                           ps_job_ws->startofvdu5str[1], ps_ws);
    if (err) {
        return err;
    }
    err = output_coordpair(core_job_ws->vdu5charsize[0],
                           core_job_ws->vdu5charsize[1], ps_ws);
    if (err) {
        return err;
    }
    err = output_coordpair(core_job_ws->vdu5autoadvance[0],
                           core_job_ws->vdu5autoadvance[1], ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("V\n", ps_ws);
    if (err) {
        return err;
    }

    core_job_ws->textbufferpos = 0;
    return NULL;
}

_kernel_oserror *vdu5_char(uint8_t ch,
                          int32_t x,
                          int32_t y,
                          CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    uint32_t pos = core_job_ws->textbufferpos;
    if (pos == 0) {
        ps_job_ws->startofvdu5str[0] = x;
        ps_job_ws->startofvdu5str[1] = y;
    }

    uint8_t *buf = (uint8_t *)core_job_ws->errorbuffer.textbuffer;
    buf[pos] = ch;
    pos++;
    core_job_ws->textbufferpos = (uint8_t)pos;

    if (pos >= textbufferlen) {
        return vdu5_emptybuffer(pos, core_ws);
    }
    return NULL;
}

_kernel_oserror *vdu5_delete(int32_t x,
                            int32_t y,
                            CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;
#if PSCoordSpeedUps
    err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
    err = colour_ensure(core_ws);
    if (err) {
        return err;
    }
#endif

    err = output_immstring("(\\177) ", ps_ws);
    if (err) {
        return err;
    }
    err = output_coordpair(x, y, ps_ws);
    if (err) {
        return err;
    }
    err = output_coordpair(core_job_ws->vdu5charsize[0],
                           core_job_ws->vdu5charsize[1], ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("0 0 V\n", ps_ws);
}

_kernel_oserror *vdu5_flush(CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    uint8_t count = core_job_ws->textbufferpos;
    if (count == 0) {
        return NULL;
    }
    return vdu5_emptybuffer(count, core_ws);
}

void vdu5_changed(CoreGlobalWorkspace *core_ws, uint32_t code) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    if ((code & ~0xFFu) != 0) {
        memset(ps_job_ws->vducharsdefined, 0, sizeof(ps_job_ws->vducharsdefined));
        return;
    }

    uint8_t *base = vducharsdefined_base(ps_job_ws);
    uint32_t index = code >> 3;
    uint8_t mask = (uint8_t)(1u << (code & 7u));
    base[index] &= (uint8_t)~mask;
}
