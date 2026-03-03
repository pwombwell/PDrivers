#include "Core/PDriver.h"
#include "Plot.h"

#include "Colour.h"
#include "PDriverPDF.h"
#include "Private.h"

#include "Core/Device.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <stddef.h>

static inline int32_t pdf_units(int32_t value) {
    return value;
}

static _kernel_oserror *pdf_moveto(int32_t x,
                                  int32_t y,
                                PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_numberspace(pdf_units(x), ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(pdf_units(y), ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("m\n", ps_ws);
}

static _kernel_oserror *pdf_lineto(int32_t x,
                                  int32_t y,
                                PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_numberspace(pdf_units(x), ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(pdf_units(y), ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("l\n", ps_ws);
}

static _kernel_oserror *pdf_closepath(PDriverPDFGlobalWorkspace *ps_ws) {
    return output_immstring("h\n", ps_ws);
}

static _kernel_oserror *pdf_stroke(PDriverPDFGlobalWorkspace *ps_ws) {
    return output_immstring("S\n", ps_ws);
}

static _kernel_oserror *pdf_fill(PDriverPDFGlobalWorkspace *ps_ws) {
    return output_immstring("f\n", ps_ws);
}

static _kernel_oserror *pdf_rect(int32_t x,
                                int32_t y,
                                int32_t w,
                                int32_t h,
                            PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_numberspace(pdf_units(x), ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(pdf_units(y), ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(pdf_units(w), ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(pdf_units(h), ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("re\n", ps_ws);
}

static _kernel_oserror *pdf_output_fixed24_8_space(int32_t value,
                                                PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_real(value, 256, ps_ws);
    if (err) {
        return err;
    }
    return output_character(' ', ps_ws);
}

static _kernel_oserror *pdf_moveto_24_8(int32_t x_24_8,
                                        int32_t y_24_8,
                                    PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = pdf_output_fixed24_8_space(x_24_8, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_output_fixed24_8_space(y_24_8, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("m\n", ps_ws);
}

static _kernel_oserror *pdf_lineto_24_8(int32_t x_24_8,
                                        int32_t y_24_8,
                                    PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = pdf_output_fixed24_8_space(x_24_8, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_output_fixed24_8_space(y_24_8, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("l\n", ps_ws);
}

static _kernel_oserror *pdf_curveto_24_8(int32_t c1x_24_8,
                                         int32_t c1y_24_8,
                                         int32_t c2x_24_8,
                                         int32_t c2y_24_8,
                                         int32_t ex_24_8,
                                         int32_t ey_24_8,
                                        PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = pdf_output_fixed24_8_space(c1x_24_8, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_output_fixed24_8_space(c1y_24_8, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_output_fixed24_8_space(c2x_24_8, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_output_fixed24_8_space(c2y_24_8, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_output_fixed24_8_space(ex_24_8, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_output_fixed24_8_space(ey_24_8, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("c\n", ps_ws);
}

static inline int32_t plot_scale_coord(int32_t value) {
    return (int32_t)((int64_t)value << 8);
}

static uint32_t plot_isqrt_u64(uint64_t value) {
    uint64_t res = 0;
    uint64_t bit = 1ull << 62;
    while (bit > value) {
        bit >>= 2;
    }
    while (bit != 0) {
        if (value >= res + bit) {
            value -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return (uint32_t)res;
}

static int32_t plot_square_root_scaled(uint32_t value) {
    uint64_t scaled = (uint64_t)value << 16;
    return (int32_t)plot_isqrt_u64(scaled);
}

static int32_t plot_timesK(int32_t value) {
    int64_t tmp = (int64_t)value * 0x8D;
    int64_t accum = tmp >> 8;
    tmp = (int64_t)value * 0x62;
    accum += (tmp >> 16);
    tmp = (int64_t)value * 0x89;
    accum += (tmp >> 24);
    return (int32_t)accum;
}

static int32_t plot_divide_and_scale(int32_t value, int32_t divisor) {
    if (divisor == 0) {
        return 0;
    }
    int32_t sign = (value < 0) ? -1 : 1;
    int64_t abs_val = (value < 0) ? -(int64_t)value : (int64_t)value;
    int64_t numerator = abs_val << 16;
    numerator += (divisor >> 1);
    int64_t q = numerator / divisor;
    return (int32_t)(sign * q);
}

static int plot_quadrant(int32_t x, int32_t y) {
    if (x < 0) {
        return (y > 0) ? 1 : 2;
    }
    if (y < 0) {
        return 3;
    }
    if (x == 0) {
        return 1;
    }
    return 0;
}

static void plot_boundary_for_quadrant(int quad, int32_t radius,
                                       int32_t *x, int32_t *y) {
    switch (quad) {
    case 1:
        *x = -radius;
        *y = 0;
        break;
    case 2:
        *x = 0;
        *y = -radius;
        break;
    case 3:
        *x = radius;
        *y = 0;
        break;
    default:
        *x = 0;
        *y = radius;
        break;
    }
}

static int plot_need_boundary(int32_t ax, int32_t ay, int32_t bx, int32_t by) {
    if (bx < 0) {
        if (ay < by) {
            return 1;
        }
        if (ay == 0) {
            return 0;
        }
        if (by < 0) {
            if (ax > bx) {
                return 1;
            }
        } else {
            if (ax < bx) {
                return 1;
            }
        }
    } else {
        if (bx == 0 && ax == 0) {
            return 0;
        }
        if (ay > by) {
            return 1;
        }
        if (by < 0) {
            if (ax > bx) {
                return 1;
            }
        } else {
            if (ax < bx) {
                return 1;
            }
        }
    }
    return 0;
}

static void plot_quarter_controls(int32_t ax, int32_t ay,
                                  int32_t radius, int32_t k,
                                  int32_t *c1x, int32_t *c1y,
                                  int32_t *c2x, int32_t *c2y) {
    if (ax != 0) {
        if (ax > 0) {
            *c1x = radius;
            *c1y = k;
            *c2x = k;
            *c2y = radius;
        } else {
            *c1x = -radius;
            *c1y = -k;
            *c2x = -k;
            *c2y = -radius;
        }
        return;
    }

    if (ay > 0) {
        *c1x = -k;
        *c1y = radius;
        *c2x = -radius;
        *c2y = k;
    } else {
        *c1x = k;
        *c1y = -radius;
        *c2x = radius;
        *c2y = -k;
    }
}

static _kernel_oserror *plot_output_circle_path(int32_t edge_x,
                                               int32_t edge_y,
                                               int32_t centre_x,
                                               int32_t centre_y,
                                            PDriverPDFGlobalWorkspace *ps_ws) {
    int32_t dx = centre_x - edge_x;
    int32_t dy = centre_y - edge_y;
    uint64_t radius_sq_64 = (uint64_t)((int64_t)dx * dx + (int64_t)dy * dy);
    uint32_t radius_sq = (radius_sq_64 > 0xFFFFFFFFull) ? 0xFFFFFFFFu : (uint32_t)radius_sq_64;
    int32_t radius = plot_square_root_scaled(radius_sq);
    if (radius <= 0) {
        return pdf_moveto(centre_x, centre_y, ps_ws);
    }
    int32_t k = plot_timesK(radius);

    int32_t cx = plot_scale_coord(centre_x);
    int32_t cy = plot_scale_coord(centre_y);
    int32_t y_bottom = cy - radius;

    _kernel_oserror *err = pdf_moveto_24_8(cx, y_bottom, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_curveto_24_8(cx + k, y_bottom,
                           cx + radius, cy - k,
                           cx + radius, cy, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_curveto_24_8(cx + radius, cy + k,
                           cx + k, cy + radius,
                           cx, cy + radius, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_curveto_24_8(cx - k, cy + radius,
                           cx - radius, cy + k,
                           cx - radius, cy, ps_ws);
    if (err) {
        return err;
    }
    return pdf_curveto_24_8(cx - radius, cy - k,
                            cx - k, y_bottom,
                            cx, y_bottom, ps_ws);
}

static _kernel_oserror *plot_output_arc_path(int32_t end_x,
                                            int32_t end_y,
                                            int32_t start_x,
                                            int32_t start_y,
                                            int32_t centre_x,
                                            int32_t centre_y,
                                        PDriverPDFGlobalWorkspace *ps_ws) {
    int32_t vx_end = end_x - centre_x;
    int32_t vy_end = end_y - centre_y;
    int32_t vx_start = start_x - centre_x;
    int32_t vy_start = start_y - centre_y;

    uint64_t radius_sq_64 = (uint64_t)((int64_t)vx_start * vx_start +
                                       (int64_t)vy_start * vy_start);
    uint32_t radius_sq = (radius_sq_64 > 0xFFFFFFFFull) ? 0xFFFFFFFFu : (uint32_t)radius_sq_64;
    int32_t radius = plot_square_root_scaled(radius_sq);
    if (radius <= 0) {
        return pdf_moveto(start_x, start_y, ps_ws);
    }
    int32_t k_quarter = plot_timesK(radius);

    int32_t bx = plot_scale_coord(vx_end);
    int32_t by = plot_scale_coord(vy_end);
    int32_t ax = plot_scale_coord(vx_start);
    int32_t ay = plot_scale_coord(vy_start);

    uint64_t end_len_sq_64 = (uint64_t)((int64_t)vx_end * vx_end +
                                        (int64_t)vy_end * vy_end);
    uint32_t end_len_sq = (end_len_sq_64 > 0xFFFFFFFFull) ? 0xFFFFFFFFu : (uint32_t)end_len_sq_64;
    int32_t end_len = plot_square_root_scaled(end_len_sq);

    if (end_len == 0) {
        bx = ax;
        by = ay;
    } else {
        bx = (int32_t)(((int64_t)bx * radius) / end_len);
        by = (int32_t)(((int64_t)by * radius) / end_len);
        if (by == 0) {
            bx = radius;
        }
        if (bx == 0) {
            by = radius;
        }
    }

    int32_t cx = plot_scale_coord(centre_x);
    int32_t cy = plot_scale_coord(centre_y);
    _kernel_oserror *err = pdf_moveto_24_8(cx + ax, cy + ay, ps_ws);
    if (err) {
        return err;
    }

    for (;;) {
        int32_t seg_x = bx;
        int32_t seg_y = by;

        int quad_a = plot_quadrant(ax, ay);
        int quad_b = plot_quadrant(bx, by);
        if (quad_a != quad_b || plot_need_boundary(ax, ay, bx, by)) {
            plot_boundary_for_quadrant(quad_a, radius, &seg_x, &seg_y);
        }

        int32_t c1x = 0;
        int32_t c1y = 0;
        int32_t c2x = 0;
        int32_t c2y = 0;

        if (ax == 0 || ay == 0) {
            plot_quarter_controls(ax, ay, radius, k_quarter,
                                  &c1x, &c1y, &c2x, &c2y);
        } else {
            int32_t ax_u = ax >> 8;
            int32_t ay_u = ay >> 8;
            int32_t bx_u = seg_x >> 8;
            int32_t by_u = seg_y >> 8;

            int64_t r9 = (int64_t)(uint32_t)radius_sq +
                         (int64_t)ax_u * bx_u +
                         (int64_t)ay_u * by_u;
            if (r9 < 0) {
                r9 = 0;
            }

            uint64_t doubled = (uint64_t)r9 * (uint64_t)(uint32_t)radius_sq;
            doubled <<= 1;
            uint32_t sqrt_val = plot_isqrt_u64(doubled);

            int32_t numerator = (int32_t)((int64_t)sqrt_val - r9);
            numerator <<= 2;

            int32_t cross = (int32_t)((int64_t)ax_u * by_u - (int64_t)ay_u * bx_u);
            if (cross == 0) {
                break;
            }
            if (cross < 0) {
                cross = -cross;
            }
            int32_t divisor = cross + (cross << 1);
            int32_t k = plot_divide_and_scale(numerator, divisor);
            if (k < 0) {
                k = -k;
            }

            c1x = ax - (int32_t)(((int64_t)k * ay) >> 16);
            c1y = ay + (int32_t)(((int64_t)k * ax) >> 16);
            c2x = seg_x + (int32_t)(((int64_t)k * seg_y) >> 16);
            c2y = seg_y - (int32_t)(((int64_t)k * seg_x) >> 16);
        }

        err = pdf_curveto_24_8(cx + c1x, cy + c1y,
                               cx + c2x, cy + c2y,
                               cx + seg_x, cy + seg_y, ps_ws);
        if (err) {
            return err;
        }

        ax = seg_x;
        ay = seg_y;
        if (ax == bx && ay == by) {
            break;
        }
    }

    return NULL;
}

static _kernel_oserror *plot_output_ellipse_path(int32_t x2,
                                                int32_t y2,
                                                int32_t x1,
                                                int32_t y1,
                                                int32_t cx,
                                                int32_t cy,
                                            PDriverPDFGlobalWorkspace *ps_ws) {
    (void)y1;
    int32_t r2 = plot_scale_coord(x2);
    int32_t r3 = plot_scale_coord(y2);
    int32_t r4 = plot_scale_coord(x1);
    int32_t r6 = plot_scale_coord(cx);
    int32_t r7 = plot_scale_coord(cy);

    int32_t p1x = r4;
    int32_t p1y = r7;
    int32_t p8x = r2;
    int32_t p8y = r3;

    r2 -= r6;
    r3 -= r7;
    r4 -= r6;

    int32_t t0 = plot_timesK(r3);
    int32_t c45y = t0 + r7;
    int32_t c315y = r7 - t0;
    int32_t py_min = r7 - r3;

    int32_t left_x = r6 - r4;
    t0 = plot_timesK(r2);
    int32_t c225x = left_x - t0;
    int32_t c135x = left_x + t0;
    int32_t right_x = r6 + r4;
    int32_t c45x = right_x + t0;
    int32_t c315x = right_x - t0;

    int32_t far_left = r6 - r2;
    t0 = plot_timesK(r4);
    int32_t c180a = far_left - t0;
    int32_t c180b = far_left + t0;
    int32_t far_right = r6 + r2;
    int32_t c0a = far_right - t0;
    int32_t c0b = far_right + t0;

    _kernel_oserror *err = pdf_moveto_24_8(p1x, p1y, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_curveto_24_8(c45x, c45y,
                           c0b, p8y,
                           p8x, p8y, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_curveto_24_8(c0a, p8y,
                           c135x, c45y,
                           left_x, r7, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_curveto_24_8(c225x, c315y,
                           c180a, py_min,
                           far_left, py_min, ps_ws);
    if (err) {
        return err;
    }
    return pdf_curveto_24_8(c180b, py_min,
                            c315x, c315y,
                            p1x, p1y, ps_ws);
}
static _kernel_oserror *plot_setup2points(int32_t x2, int32_t y2,
                                         int32_t x1, int32_t y1,
                                         CoreGlobalWorkspace *core_ws) {
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_ws->currentws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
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
    (void)x2;
    (void)y2;
    (void)x1;
    (void)y1;
    return NULL;
}

static _kernel_oserror *plot_setup3points(int32_t x2, int32_t y2,
                                         int32_t x1, int32_t y1,
                                         int32_t x0, int32_t y0,
                                         CoreGlobalWorkspace *core_ws) {
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_ws->currentws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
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
    (void)x2;
    (void)y2;
    (void)x1;
    (void)y1;
    (void)x0;
    (void)y0;
    return NULL;
}

static _kernel_oserror *plot_setupcircle(int32_t x2, int32_t y2,
                                        int32_t x1, int32_t y1,
                                        CoreGlobalWorkspace *core_ws) {
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_ws->currentws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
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
    (void)x2;
    (void)y2;
    (void)x1;
    (void)y1;
    return NULL;
}

static _kernel_oserror *plot_setuparc(int32_t x2, int32_t y2,
                                     int32_t x1, int32_t y1,
                                     int32_t x0, int32_t y0,
                                     CoreGlobalWorkspace *core_ws) {
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_ws->currentws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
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
    return NULL;
}

static _kernel_oserror *plot_setupellipse(int32_t x2, int32_t y2,
                                         int32_t x1, int32_t y1,
                                         int32_t x0, int32_t y0,
                                         CoreGlobalWorkspace *core_ws) {
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_ws->currentws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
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
    (void)x2;
    (void)y2;
    (void)x1;
    (void)y1;
    (void)x0;
    (void)y0;
    return NULL;
}

static _kernel_oserror *plot_line_common(int32_t x2, int32_t y2,
                                        int32_t x1, int32_t y1,
                                        CoreGlobalWorkspace *core_ws) {
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setup2points(x2, y2, x1, y1, core_ws);
    if (err) {
        return err;
    }
    err = pdf_moveto(x1, y1, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_lineto(x2, y2, ps_ws);
    if (err) {
        return err;
    }
    return pdf_stroke(ps_ws);
}

_kernel_oserror *plot_linebothends(int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    return plot_line_common(x2, y2, x1, y1, core_ws);
}

_kernel_oserror *plot_linestartonly(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    return plot_line_common(x2, y2, x1, y1, core_ws);
}

_kernel_oserror *plot_lineendonly(int32_t x2, int32_t y2,
                                 int32_t x1, int32_t y1,
                                 int32_t x0, int32_t y0,
                                 CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    return plot_line_common(x2, y2, x1, y1, core_ws);
}

_kernel_oserror *plot_linenoends(int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    return plot_line_common(x2, y2, x1, y1, core_ws);
}

_kernel_oserror *plot_line(int32_t x2, int32_t y2,
                          int32_t x1, int32_t y1,
                          int32_t x0, int32_t y0,
                          CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    return plot_line_common(x2, y2, x1, y1, core_ws);
}

#if defined(RealDottedLines) && RealDottedLines
static void plot_noend(int32_t *x2, int32_t *y2, int32_t x1, int32_t y1) {
    if (*x2 < x1) {
        *x2 += 2;
    } else if (*x2 > x1) {
        *x2 -= 2;
    }
    if (*y2 < y1) {
        *y2 += 2;
    } else if (*y2 > y1) {
        *y2 -= 2;
    }
}

static void plot_nostart(int32_t *x1, int32_t *y1, int32_t x2, int32_t y2) {
    if (*x1 < x2) {
        *x1 += 2;
    } else if (*x1 > x2) {
        *x1 -= 2;
    }
    if (*y1 < y2) {
        *y1 += 2;
    } else if (*y1 > y2) {
        *y1 -= 2;
    }
}

static _kernel_oserror *plot_generate_dot_dash(int32_t *dash_values,
                                              uint32_t *dash_count_out) {
    uint32_t r0 = 163;
    uint32_t r1 = 242;
    uint32_t r2 = 65;
    _kernel_oserror *err = XOS_Byte(&r0, &r1, &r2);
    if (err) {
        return err;
    }

    uint32_t length = r2 & 0x3Fu;
    if (length == 0u) {
        length = 64u;
    }

    uint32_t pattern_words[3];
    uint8_t *pattern_bytes = (uint8_t *)pattern_words;
    pattern_bytes[0] = 6;
    r0 = 10;
    err = XOS_Word(r0, pattern_bytes);
    if (err) {
        return err;
    }

    uint32_t w0 = pattern_words[0];
    uint32_t w1 = pattern_words[1];
    uint32_t w2 = pattern_words[2];

    uint32_t low = (w0 >> 8) | (w1 << 24);
    uint32_t high = (w1 >> 8) | (w2 << 24);
    uint64_t bits = ((uint64_t)high << 32) | low;

    uint32_t count = 0;
    int32_t accum = 0;
    int state = 1; /* dot */

    for (uint32_t i = 0; i < length; ++i) {
        int bit = (bits >> 63) & 1;
        bits <<= 1;
        if (bit == state) {
            accum += 0x200;
        } else {
            dash_values[count++] = accum;
            accum = 0x200;
            state ^= 1;
        }
    }

    dash_values[count++] = accum;
    if ((count & 1u) != 0u) {
        dash_values[count++] = 0;
    }
    *dash_count_out = count;
    return NULL;
}

static _kernel_oserror *plot_emit_dash_pattern(const int32_t *dash_values,
                                              uint32_t dash_count,
                                            PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_immstring("[ ", ps_ws);
    if (err) {
        return err;
    }

    for (uint32_t i = 0; i < dash_count; ++i) {
        err = output_real(dash_values[i], 256, ps_ws);
        if (err) {
            return err;
        }
        err = output_character(' ', ps_ws);
        if (err) {
            return err;
        }
    }

    return output_immstring("] 0 d\n", ps_ws);
}

_kernel_oserror *plot_dottedbothends(int32_t x2, int32_t y2,
                                    int32_t x1, int32_t y1,
                                    int32_t x0, int32_t y0,
                                    CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setup2points(x2, y2, x1, y1, core_ws);
    if (err) {
        return err;
    }

    int32_t dash_values[66];
    uint32_t dash_count = 0;
    err = plot_generate_dot_dash(dash_values, &dash_count);
    if (err) {
        return err;
    }

    err = output_immstring("q\n", ps_ws);
    if (err) {
        return err;
    }

    err = plot_emit_dash_pattern(dash_values, dash_count, ps_ws);
    if (err) {
        return err;
    }

    err = pdf_moveto(x1, y1, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_lineto(x2, y2, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_stroke(ps_ws);
    if (err) {
        return err;
    }

    return output_immstring("Q\n", ps_ws);
}

_kernel_oserror *plot_dottedstartonly(int32_t x2, int32_t y2,
                                     int32_t x1, int32_t y1,
                                     int32_t x0, int32_t y0,
                                     CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    plot_noend(&x2, &y2, x1, y1);
    return plot_dottedbothends(x2, y2, x1, y1, x0, y0,
                               core_ws);
}

_kernel_oserror *plot_dottedendonly(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    plot_nostart(&x1, &y1, x2, y2);
    return plot_dottedbothends(x2, y2, x1, y1, x0, y0,
                               core_ws);
}

_kernel_oserror *plot_dottednoends(int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    plot_nostart(&x1, &y1, x2, y2);
    plot_noend(&x2, &y2, x1, y1);
    return plot_dottedbothends(x2, y2, x1, y1, x0, y0,
                               core_ws);
}

_kernel_oserror *plot_dotted(int32_t x2, int32_t y2,
                            int32_t x1, int32_t y1,
                            int32_t x0, int32_t y0,
                            CoreGlobalWorkspace *core_ws) {
    return plot_dottedbothends(x2, y2, x1, y1, x0, y0,
                               core_ws);
}
#endif

_kernel_oserror *plot_point(int32_t x2, int32_t y2,
                           int32_t x1, int32_t y1,
                           int32_t x0, int32_t y0,
                           CoreGlobalWorkspace *core_ws) {
    (void)x1;
    (void)y1;
    (void)x0;
    (void)y0;

    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_ws->currentws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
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

    err = pdf_moveto(x2, y2, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_lineto(x2 + 1, y2, ps_ws);
    if (err) {
        return err;
    }
    return pdf_stroke(ps_ws);
}

_kernel_oserror *plot_triangle(int32_t x2, int32_t y2,
                              int32_t x1, int32_t y1,
                              int32_t x0, int32_t y0,
                              CoreGlobalWorkspace *core_ws) {
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setup3points(x2, y2, x1, y1, x0, y0,
                                            core_ws);
    if (err) {
        return err;
    }
    err = pdf_moveto(x0, y0, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_lineto(x1, y1, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_lineto(x2, y2, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_closepath(ps_ws);
    if (err) {
        return err;
    }
    return pdf_stroke(ps_ws);
}

_kernel_oserror *plot_rectangle(int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setup2points(x2, y2, x1, y1, core_ws);
    if (err) {
        return err;
    }
    int32_t left = (x2 < x1) ? x2 : x1;
    int32_t bottom = (y2 < y1) ? y2 : y1;
    int32_t width = (x2 < x1) ? (x1 - x2) : (x2 - x1);
    int32_t height = (y2 < y1) ? (y1 - y2) : (y2 - y1);

    err = pdf_rect(left, bottom, width, height, ps_ws);
    if (err) {
        return err;
    }
    return pdf_stroke(ps_ws);
}

_kernel_oserror *plot_parallelogram(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreGlobalWorkspace *core_ws) {
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setup3points(x2, y2, x1, y1, x0, y0,
                                            core_ws);
    if (err) {
        return err;
    }
    int32_t dx = x2 - x0;
    int32_t dy = y2 - y0;
    int32_t x3 = x1 + dx;
    int32_t y3 = y1 + dy;

    err = pdf_moveto(x0, y0, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_lineto(x1, y1, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_lineto(x3, y3, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_lineto(x2, y2, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_closepath(ps_ws);
    if (err) {
        return err;
    }
    return pdf_stroke(ps_ws);
}

_kernel_oserror *plot_strokecircle(int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setupcircle(x2, y2, x1, y1,
                                           core_ws);
    if (err) {
        return err;
    }
    err = plot_output_circle_path(x2, y2, x1, y1, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_closepath(ps_ws);
    if (err) {
        return err;
    }
    return pdf_stroke(ps_ws);
}

_kernel_oserror *plot_fillcircle(int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setupcircle(x2, y2, x1, y1,
                                           core_ws);
    if (err) {
        return err;
    }
    err = plot_output_circle_path(x2, y2, x1, y1, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_closepath(ps_ws);
    if (err) {
        return err;
    }
    return pdf_fill(ps_ws);
}

_kernel_oserror *plot_strokearc(int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreGlobalWorkspace *core_ws) {
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setuparc(x2, y2, x1, y1, x0, y0,
                                        core_ws);
    if (err) {
        return err;
    }
    err = plot_output_arc_path(x2, y2, x1, y1, x0, y0, ps_ws);
    if (err) {
        return err;
    }
    return pdf_stroke(ps_ws);
}

_kernel_oserror *plot_fillchord(int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreGlobalWorkspace *core_ws) {
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setuparc(x2, y2, x1, y1, x0, y0,
                                        core_ws);
    if (err) {
        return err;
    }
    err = plot_output_arc_path(x2, y2, x1, y1, x0, y0, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_closepath(ps_ws);
    if (err) {
        return err;
    }
    return pdf_fill(ps_ws);
}

_kernel_oserror *plot_fillsector(int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreGlobalWorkspace *core_ws) {
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setuparc(x2, y2, x1, y1, x0, y0,
                                        core_ws);
    if (err) {
        return err;
    }
    err = plot_output_arc_path(x2, y2, x1, y1, x0, y0, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_lineto(x0, y0, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_closepath(ps_ws);
    if (err) {
        return err;
    }
    return pdf_fill(ps_ws);
}

_kernel_oserror *plot_strokeellipse(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreGlobalWorkspace *core_ws) {
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setupellipse(x2, y2, x1, y1, x0, y0,
                                            core_ws);
    if (err) {
        return err;
    }
    err = plot_output_ellipse_path(x2, y2, x1, y1, x0, y0, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_closepath(ps_ws);
    if (err) {
        return err;
    }
    return pdf_stroke(ps_ws);
}

_kernel_oserror *plot_fillellipse(int32_t x2, int32_t y2,
                                 int32_t x1, int32_t y1,
                                 int32_t x0, int32_t y0,
                                 CoreGlobalWorkspace *core_ws) {
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setupellipse(x2, y2, x1, y1, x0, y0,
                                            core_ws);
    if (err) {
        return err;
    }
    err = plot_output_ellipse_path(x2, y2, x1, y1, x0, y0, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_closepath(ps_ws);
    if (err) {
        return err;
    }
    return pdf_fill(ps_ws);
}

_kernel_oserror *plot_fillclipbox(CoreGlobalWorkspace *core_ws) {
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    int32_t left = core_job_ws->graphicswindow[0];
    int32_t bottom = core_job_ws->graphicswindow[1];
    int32_t right = core_job_ws->graphicswindow[2];
    int32_t top = core_job_ws->graphicswindow[3];

    int32_t width = right - left;
    int32_t height = top - bottom;
    if (width <= 0 || height <= 0) {
        return NULL;
    }

    _kernel_oserror *err = pdf_rect(left, bottom, width, height, ps_ws);
    if (err) {
        return err;
    }
    return pdf_fill(ps_ws);
}
