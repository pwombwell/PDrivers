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
                          CoreWS& ws)
{
    (void)handle;
    CoreJobWS *core_job_ws = ws.currentws;
    if (core_job_ws->disabled & disabled_nullclip) {
        return nullptr;
    }

    JobWS *job_ws = (JobWS *)ws.currentws;
    uint8_t saved = ws.passthrough;
    ws.passthrough = (uint8_t)(saved | passthrough_spr);

    _kernel_oserror *err = vdu_counted_string(ws, set_text_width_string);
    if (err) {
        ws.passthrough = saved;
        return err;
    }

    int32_t size_x = XScale(job_ws, core_job_ws->vdu5().charSize().x.raw());
    size_x >>= bufferpix_l2size;
    err = vdu_pair(ws, (uint32_t)size_x);
    if (err) {
        ws.passthrough = saved;
        return err;
    }

    int32_t size_y = YScale(job_ws, core_job_ws->vdu5().charSize().y.raw());
    size_y >>= bufferpix_l2size;
    err = vdu_pair(ws, (uint32_t)size_y);
    if (err) {
        ws.passthrough = saved;
        return err;
    }

    err = vdu_pair(ws, 0);
    if (err) {
        ws.passthrough = saved;
        return err;
    }

    int32_t x_scaled = XScale(job_ws, x << 8);
    x_scaled -= (int32_t)job_ws->output().currentXOffset();
    int32_t x_pos = x_scaled >> 8;

    int32_t y_scaled = YScale(job_ws, y << 8);
    y_scaled -= (int32_t)job_ws->output().currentYOffset();
    int32_t y_pos = y_scaled >> 8;
    y_pos -= (1 << bufferpix_l2size);

    err = vdu_pair(ws, 25 + (4 << 8));
    if (err) {
        ws.passthrough = saved;
        return err;
    }
    err = vdu_pair(ws, (uint32_t)x_pos);
    if (err) {
        ws.passthrough = saved;
        return err;
    }
    err = vdu_pair(ws, (uint32_t)y_pos);
    if (err) {
        ws.passthrough = saved;
        return err;
    }

    err = vdu_char(ws, ch);
    ws.passthrough = saved;
    return err;
}

_kernel_oserror *vdu5_delete(int32_t handle,
                            int32_t x,
                            int32_t y,
                            CoreWS& ws)
{
    _kernel_oserror *err = vdu5_char(handle, (uint8_t)' ', x, y, ws);
    if (err) {
        return err;
    }

    uint8_t saved = ws.passthrough;
    ws.passthrough = (uint8_t)(saved | passthrough_spr);
    err = vdu_char(ws, 127);
    ws.passthrough = saved;
    return err;
}

_kernel_oserror *vdu5_flush(int32_t handle,
                           CoreWS& ws)
{
    (void)handle;
    (void)ws;
    return nullptr;
}

void vdu5_changed(CoreWS& ws, uint32_t code) {
    (void)ws;
    (void)code;
}
