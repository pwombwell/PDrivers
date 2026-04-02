#include "Core/PDriver.h"
#include "Core/VDU5.h"

#include "Private.h"

#include "Core/Constants.h"
#include "Core/Intercept.h"
#include "Core/Job.h"
#include "Core/Workspace.h"

static const uint8_t set_text_width_string[] = {4, 23, 17, 7, 6};

MyError vdu5_char(uint8_t ch,
                           int32_t x,
                           int32_t y,
                           CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    if (core_job_ws->disabled & Disabled_NullClip) {
        return nullptr;
    }

    JobWS *job_ws = (JobWS *)ws.currentws;
    AutoPassthrough autoPT(ws.m_interceptor, Passthrough_Sprite);

    MyError err = vdu_counted_string(ws, set_text_width_string);
    if (err) {
        return err;
    }

    int32_t size_x = XScale(job_ws, core_job_ws->vdu5().charSize().width.raw());
    size_x >>= bufferpix_l2size;
    err = vdu_pair(ws, (uint32_t)size_x);
    if (err) {
        return err;
    }

    int32_t size_y = YScale(job_ws, core_job_ws->vdu5().charSize().height.raw());
    size_y >>= bufferpix_l2size;
    err = vdu_pair(ws, (uint32_t)size_y);
    if (err) {
        return err;
    }

    err = vdu_pair(ws, 0);
    if (err) {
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
        return err;
    }
    err = vdu_pair(ws, (uint32_t)x_pos);
    if (err) {
        return err;
    }
    err = vdu_pair(ws, (uint32_t)y_pos);
    if (err) {
        return err;
    }

    err = vdu_char(ws, ch);
    return err;
}

MyError vdu5_delete(int32_t x,
                             int32_t y,
                             CoreWS& ws)
{
    MyError err = vdu5_char((uint8_t)' ', x, y, ws);
    if (err) {
        return err;
    }

    AutoPassthrough autoPT(ws.m_interceptor, Passthrough_Sprite);
    err = vdu_char(ws, 127);
    return err;
}

MyError vdu5_flush(CoreWS& ws)
{
    (void)ws;
    return nullptr;
}

void vdu5_changed(CoreWS& ws, uint32_t code) {
    (void)ws;
    (void)code;
}
