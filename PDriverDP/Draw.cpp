#include "Core/PDriver.h"
#include "Draw.h"

#include "Private.h"

#include "Core/Constants.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

static const int32_t identity_matrix[6] = {
    0x10000, 0, 0, 0x10000, 0, 0
};

static int32_t compute_flatness(PDriverDPJobWorkspace *job_ws,
                                int32_t flatness) {
    if (flatness != 0) {
        return flatness;
    }

    int32_t flat = 512;
    int32_t scale = job_ws->job_currentXscale;
    if (job_ws->job_currentYscale > scale) {
        scale = job_ws->job_currentYscale;
    }

    int32_t scaled = 0;
    divide_and_scale(flat * 180, scale, &scaled);
    flat = scaled >> bufferpix_l2size;
    if (flat == 0) {
        flat = 1;
    }
    return flat;
}

static const int32_t *prepare_draw_matrix(CoreJobWorkspace *core_job_ws,
                                          PDriverDPJobWorkspace *job_ws,
                                          const int32_t *matrix) {
    int32_t *draw_matrix = (int32_t *)(void *)job_ws->job_DrawMatrix;
    if (!matrix) {
        matrix = identity_matrix;
    }

    int32_t tx = matrix[4];
    tx -= (core_job_ws->usersoffset[0] << 8);
    tx = XScale(job_ws, tx);
    tx -= (int32_t)job_ws->job_currentXoffset;
    draw_matrix[4] = tx;

    int32_t ty = matrix[5];
    ty -= (core_job_ws->usersoffset[1] << 8);
    ty = YScale(job_ws, ty);
    ty -= (int32_t)job_ws->job_currentYoffset;
    draw_matrix[5] = ty;

    draw_matrix[0] = XScale(job_ws, matrix[0]);
    draw_matrix[2] = XScale(job_ws, matrix[2]);
    draw_matrix[1] = YScale(job_ws, matrix[1]);
    draw_matrix[3] = YScale(job_ws, matrix[3]);

    return draw_matrix;
}

static _kernel_oserror *draw_fill(const uint8_t *path,
                                 uint32_t flags,
                                 const int32_t *matrix,
                                 int32_t flatness,
                                 CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    if (core_job_ws->disabled & disabled_nullclip) {
        return NULL;
    }

    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)core_job_ws;
    int32_t flat = compute_flatness(job_ws, flatness);
    const int32_t *draw_matrix = prepare_draw_matrix(core_job_ws, job_ws, matrix);

    uint8_t saved = core_ws->passthrough;
    core_ws->passthrough = (uint8_t)(saved | passthrough_draw);
    _kernel_oserror *err = XDraw_Fill(path, flags, draw_matrix, flat);
    core_ws->passthrough = saved;
    return err;
}

static _kernel_oserror *draw_stroke_internal(const uint8_t *path,
                                            uint32_t flags,
                                            const int32_t *matrix,
                                            int32_t flatness,
                                            int32_t thickness,
                                            const uint32_t *cap_join,
                                            const uint32_t *dash,
                                            CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    if (core_job_ws->disabled & disabled_nullclip) {
        return NULL;
    }

    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)core_job_ws;
    int32_t flat = compute_flatness(job_ws, flatness);
    const int32_t *draw_matrix = prepare_draw_matrix(core_job_ws, job_ws, matrix);

    uint8_t saved = core_ws->passthrough;
    core_ws->passthrough = (uint8_t)(saved | passthrough_draw);
    _kernel_oserror *err = XDraw_Stroke(path, flags, draw_matrix, flat,
                                       thickness, cap_join, dash);
    core_ws->passthrough = saved;
    return err;
}

_kernel_oserror *draw_boundaryonly(const uint8_t *path,
                                  uint32_t flags,
                                  const int32_t *matrix,
                                  int32_t flatness,
                                  CoreGlobalWorkspace *core_ws) {
    (void)flags;
    return draw_fill(path, 0x18u, matrix, flatness, core_ws);
}

_kernel_oserror *draw_interiornobdry(const uint8_t *path,
                                    uint32_t flags,
                                    const int32_t *matrix,
                                    int32_t flatness,
                                    CoreGlobalWorkspace *core_ws) {
    uint32_t fill_flags = flags | 0x20u;
    return draw_fill(path, fill_flags, matrix, flatness, core_ws);
}

_kernel_oserror *draw_interior(const uint8_t *path,
                              uint32_t flags,
                              const int32_t *matrix,
                              int32_t flatness,
                              CoreGlobalWorkspace *core_ws) {
    uint32_t fill_flags = flags | 0x30u;
    return draw_fill(path, fill_flags, matrix, flatness, core_ws);
}

_kernel_oserror *draw_interiorwithbdry(const uint8_t *path,
                                      uint32_t flags,
                                      const int32_t *matrix,
                                      int32_t flatness,
                                      CoreGlobalWorkspace *core_ws) {
    uint32_t fill_flags = flags | 0x38u;
    return draw_fill(path, fill_flags, matrix, flatness, core_ws);
}

_kernel_oserror *draw_strokenobdry(const uint8_t *path,
                                  const int32_t *matrix,
                                  int32_t flatness,
                                  int32_t thickness,
                                  const uint32_t *cap_join,
                                  const uint32_t *dash,
                                  CoreGlobalWorkspace *core_ws) {
    return draw_stroke_internal(path, 0x20u, matrix, flatness,
                                thickness, cap_join, dash, core_ws);
}

_kernel_oserror *draw_stroke(const uint8_t *path,
                            const int32_t *matrix,
                            int32_t flatness,
                            int32_t thickness,
                            const uint32_t *cap_join,
                            const uint32_t *dash,
                            CoreGlobalWorkspace *core_ws) {
    return draw_stroke_internal(path, 0x30u, matrix, flatness,
                                thickness, cap_join, dash, core_ws);
}

_kernel_oserror *draw_strokewithbdry(const uint8_t *path,
                                    const int32_t *matrix,
                                    int32_t flatness,
                                    int32_t thickness,
                                    const uint32_t *cap_join,
                                    const uint32_t *dash,
                                    CoreGlobalWorkspace *core_ws) {
    return draw_stroke_internal(path, 0x38u, matrix, flatness,
                                thickness, cap_join, dash, core_ws);
}

_kernel_oserror *draw_thinstroke(const uint8_t *path,
                                const int32_t *matrix,
                                int32_t flatness,
                                const uint32_t *dash,
                                CoreGlobalWorkspace *core_ws) {
    return draw_stroke_internal(path, 0u, matrix, flatness, 0,
                                NULL, dash, core_ws);
}
