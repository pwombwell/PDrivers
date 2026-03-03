#include "Core/PDriver.h"
#include "Vdu5.h"

#include "Private.h"

#include "Core/Constants.h"
#include "Core/Job.h"
#include "Core/Workspace.h"

static const uint8_t set_text_width_string[] = {4, 23, 17, 7, 6};

_kernel_oserror *vdu5_char(int32_t handle,
                          uint8_t ch,
                          int32_t x,
                          int32_t y,
                          CoreGlobalWorkspace *core_ws) {
    (void)handle;
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    if (core_job_ws->disabled & disabled_nullclip) {
        return NULL;
    }

    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)core_job_ws;
    uint8_t saved = core_ws->passthrough;
    core_ws->passthrough = (uint8_t)(saved | passthrough_spr);

    _kernel_oserror *err = vdu_counted_string(core_ws, set_text_width_string);
    if (err) {
        core_ws->passthrough = saved;
        return err;
    }

    int32_t size_x = XScale(job_ws, core_job_ws->vdu5charsize[0]);
    size_x >>= bufferpix_l2size;
    err = vdu_pair(core_ws, (uint32_t)size_x);
    if (err) {
        core_ws->passthrough = saved;
        return err;
    }

    int32_t size_y = YScale(job_ws, core_job_ws->vdu5charsize[1]);
    size_y >>= bufferpix_l2size;
    err = vdu_pair(core_ws, (uint32_t)size_y);
    if (err) {
        core_ws->passthrough = saved;
        return err;
    }

    err = vdu_pair(core_ws, 0);
    if (err) {
        core_ws->passthrough = saved;
        return err;
    }

    int32_t x_scaled = XScale(job_ws, x << 8);
    x_scaled -= (int32_t)job_ws->job_currentXoffset;
    int32_t x_pos = x_scaled >> 8;

    int32_t y_scaled = YScale(job_ws, y << 8);
    y_scaled -= (int32_t)job_ws->job_currentYoffset;
    int32_t y_pos = y_scaled >> 8;
    y_pos -= (1 << bufferpix_l2size);

    err = vdu_pair(core_ws, 25 + (4 << 8));
    if (err) {
        core_ws->passthrough = saved;
        return err;
    }
    err = vdu_pair(core_ws, (uint32_t)x_pos);
    if (err) {
        core_ws->passthrough = saved;
        return err;
    }
    err = vdu_pair(core_ws, (uint32_t)y_pos);
    if (err) {
        core_ws->passthrough = saved;
        return err;
    }

    err = vdu_char(core_ws, ch);
    core_ws->passthrough = saved;
    return err;
}

_kernel_oserror *vdu5_delete(int32_t handle,
                            int32_t x,
                            int32_t y,
                            CoreGlobalWorkspace *core_ws) {
    _kernel_oserror *err = vdu5_char(handle, (uint8_t)' ', x, y, core_ws);
    if (err) {
        return err;
    }

    uint8_t saved = core_ws->passthrough;
    core_ws->passthrough = (uint8_t)(saved | passthrough_spr);
    err = vdu_char(core_ws, 127);
    core_ws->passthrough = saved;
    return err;
}

_kernel_oserror *vdu5_flush(int32_t handle,
                           CoreGlobalWorkspace *core_ws) {
    (void)handle;
    (void)core_ws;
    return NULL;
}

void vdu5_changed(CoreGlobalWorkspace *core_ws, uint32_t code) {
    (void)core_ws;
    (void)code;
}
