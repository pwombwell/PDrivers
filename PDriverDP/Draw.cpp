#include "Core/PDriver.h"
#include "Draw.h"

#include "Private.h"

#include "Core/Constants.h"
#include "Core/Intercept.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

static int32_t compute_flatness(JobWS *job_ws,
                                int32_t flatness) {
    if (flatness != 0) {
        return flatness;
    }

    int32_t flat = 512;
    int32_t scale = (int32_t)job_ws->output().currentXScale();
    if ((int32_t)job_ws->output().currentYScale() > scale) {
        scale = (int32_t)job_ws->output().currentYScale();
    }

    int32_t scaled = divide_and_scale(flat * 180, scale);
    flat = scaled >> bufferpix_l2size;
    if (flat == 0) {
        flat = 1;
    }
    return flat;
}

static Base::Fixed<16> draw_axis_scale(const JobWS& job_ws, bool x_axis)
{
    Base::Fixed<16> scale = x_axis
        ? job_ws.output().currentXScaleNEW()
        : job_ws.output().currentYScaleNEW();

    int64_t raw = (int64_t)scale.raw() * 2;
    raw = raw >= 0 ? (raw + 90) / 180 : -((-raw + 90) / 180);
    return Base::Fixed<16>::fromRaw((int32_t)raw);
}

static Draw::Matrix prepare_draw_matrix(const CoreJobWS& core_job_ws,
                                        const JobWS& job_ws,
                                        const Draw::Matrix* matrixPtr)
{
    Draw::Matrix matrix = matrixPtr ? *matrixPtr : Draw::Matrix::identity();

    matrix.translate(-Draw::fromOSUnit(core_job_ws.usersoffset));
    matrix.scaleX(draw_axis_scale(job_ws, true));
    matrix.scaleY(draw_axis_scale(job_ws, false));
    matrix.translate(-job_ws.output().currentOffset());

    return matrix;
}

static MyError draw_fill(const uint8_t *path,
                                 uint32_t flags,
                                 const Draw::Matrix *matrix,
                                 int32_t flatness,
                                 CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    if (core_job_ws->disabled & Disabled_NullClip) {
        return nullptr;
    }

    JobWS *job_ws = (JobWS *)ws.currentws;
    int32_t flat = compute_flatness(job_ws, flatness);
    Draw::Matrix draw_matrix = prepare_draw_matrix(*core_job_ws, *job_ws, matrix);

    AutoPassthrough autoPT(ws.m_interceptor, Passthrough_Draw);
    MyError err = XDraw_Fill(path, flags, &draw_matrix, flat);
    return err;
}

static MyError draw_stroke_internal(const uint8_t *path,
                                            uint32_t flags,
                                            const Draw::Matrix *matrix,
                                            int32_t flatness,
                                            int32_t thickness,
                                            const uint32_t *cap_join,
                                            const uint32_t *dash,
                                            CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    if (core_job_ws->disabled & Disabled_NullClip) {
        return nullptr;
    }

    JobWS *job_ws = (JobWS *)ws.currentws;
    int32_t flat = compute_flatness(job_ws, flatness);
    Draw::Matrix draw_matrix = prepare_draw_matrix(*core_job_ws, *job_ws, matrix);

    AutoPassthrough autoPT(ws.m_interceptor, Passthrough_Draw);
    MyError err = XDraw_Stroke(path, flags, &draw_matrix, flat,
                                       thickness, cap_join, dash);
    return err;
}

MyError draw_boundaryonly(const uint8_t *path,
                                  const Draw::Matrix *matrix,
                                  int32_t flatness,
                                  CoreWS& ws)
{
    return draw_fill(path, 0x18u, matrix, flatness, ws);
}

MyError draw_interiornobdry(const uint8_t *path,
                                    uint32_t flags,
                                    const Draw::Matrix *matrix,
                                    int32_t flatness,
                                    CoreWS& ws)
{
    uint32_t fill_flags = flags | 0x20u;
    return draw_fill(path, fill_flags, matrix, flatness, ws);
}

MyError draw_interior(const uint8_t *path,
                              uint32_t flags,
                              const Draw::Matrix *matrix,
                              int32_t flatness,
                              CoreWS& ws)
{
    uint32_t fill_flags = flags | 0x30u;
    return draw_fill(path, fill_flags, matrix, flatness, ws);
}

MyError draw_interiorwithbdry(const uint8_t *path,
                                      uint32_t flags,
                                      const Draw::Matrix *matrix,
                                      int32_t flatness,
                                      CoreWS& ws)
{
    uint32_t fill_flags = flags | 0x38u;
    return draw_fill(path, fill_flags, matrix, flatness, ws);
}

MyError draw_strokenobdry(const uint8_t *path,
                                  const Draw::Matrix *matrix,
                                  int32_t flatness,
                                  int32_t thickness,
                                  const uint32_t *cap_join,
                                  const uint32_t *dash,
                                  CoreWS& ws)
{
    return draw_stroke_internal(path, 0x20u, matrix, flatness,
                                thickness, cap_join, dash, ws);
}

MyError draw_stroke(const uint8_t *path,
                            const Draw::Matrix *matrix,
                            int32_t flatness,
                            int32_t thickness,
                            const uint32_t *cap_join,
                            const uint32_t *dash,
                            CoreWS& ws)
{
    return draw_stroke_internal(path, 0x30u, matrix, flatness,
                                thickness, cap_join, dash, ws);
}

MyError draw_strokewithbdry(const uint8_t *path,
                                    const Draw::Matrix *matrix,
                                    int32_t flatness,
                                    int32_t thickness,
                                    const uint32_t *cap_join,
                                    const uint32_t *dash,
                                    CoreWS& ws)
{
    return draw_stroke_internal(path, 0x38u, matrix, flatness,
                                thickness, cap_join, dash, ws);
}

MyError draw_thinstroke(const uint8_t *path,
                                const Draw::Matrix *matrix,
                                int32_t flatness,
                                const uint32_t *dash,
                                CoreWS& ws)
{
    return draw_stroke_internal(path, 0u, matrix, flatness, 0,
                                nullptr, dash, ws);
}
