#include "Core/PDriver.h"
#include "Plot.h"

#include "JobWS.h"
#include "Private.h"

#include "Core/Constants.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <stdint.h>

static const uint32_t joinstyles[2] = {0u, 0x10000u};

static const uint8_t plot_clgstring[] = {
    12, 25, 4, 0, 0, 0, 0, 25, (uint8_t)(5 + 96), 255, 127, 255, 127
};

static inline int32_t scale_coord(int32_t value) {
    return (int32_t)((int64_t)value << 8);
}

static inline int32_t *plot_path_words(PDriverDPJobWorkspace *job_ws) {
    return (int32_t *)(void *)job_ws->job_path;
}

static const int32_t *plot_builddrawmatrix(PDriverDPJobWorkspace *job_ws,
                                           CoreJobWorkspace *core_job_ws) {
    int32_t *matrix = (int32_t *)(void *)job_ws->job_DrawMatrix;
    matrix[0] = 0x10000;
    matrix[1] = 0;
    matrix[2] = 0;
    matrix[3] = 0x10000;
    matrix[4] = scale_coord(core_job_ws->usersoffset[0]);
    matrix[5] = scale_coord(core_job_ws->usersoffset[1]);
    return matrix;
}

static _kernel_oserror *plot_strokeit(const int32_t *path,
                                     PDriverDPJobWorkspace *job_ws,
                                     CoreGlobalWorkspace *core_ws) {
    uint32_t flags = 0;
#if PrinterDrawBit
    flags |= (1u << 16);
#endif
    const int32_t *matrix = plot_builddrawmatrix(job_ws, core_ws->currentws);
    const uint32_t *dash = NULL;
    if (job_ws->job_dashstyle != 0u) {
        dash = (const uint32_t *)(uintptr_t)job_ws->job_dashstyle;
    }
    return XDraw_Stroke(path, flags, matrix, 0, 512, joinstyles, dash);
}

static _kernel_oserror *plot_fillit(const int32_t *path,
                                   PDriverDPJobWorkspace *job_ws,
                                   CoreGlobalWorkspace *core_ws) {
    uint32_t flags = 0;
#if PrinterDrawBit
    flags |= (1u << 16);
#endif
    const int32_t *matrix = plot_builddrawmatrix(job_ws, core_ws->currentws);
    _kernel_oserror *err = XDraw_Fill(path, flags, matrix, 0);
    if (err) {
        return err;
    }
    return plot_strokeit(path, job_ws, core_ws);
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

static void get_radius_and_bezier_factor(uint32_t radius_sq,
                                         int32_t *radius_out,
                                         int32_t *k_out) {
    int32_t radius = (int32_t)SquareRoot(radius_sq);
    if (radius_out) {
        *radius_out = radius;
    }
    if (k_out) {
        *k_out = plot_timesK(radius);
    }
}

static const int32_t *plot_generate_line_path(PDriverDPJobWorkspace *job_ws,
                                              int32_t x2, int32_t y2,
                                              int32_t x1, int32_t y1) {
    int32_t *path = plot_path_words(job_ws);
    path[0] = 2;
    path[1] = scale_coord(x1);
    path[2] = scale_coord(y1);
    path[3] = 8;
    path[4] = scale_coord(x2);
    path[5] = scale_coord(y2);
    path[6] = 0;
    return path;
}

static const int32_t *plot_generate_circle_path(PDriverDPJobWorkspace *job_ws,
                                                int32_t x2, int32_t y2,
                                                int32_t x1, int32_t y1) {
    int32_t dx = x1 - x2;
    int32_t dy = y1 - y2;
    uint32_t radius_sq = (uint32_t)((int64_t)dx * dx + (int64_t)dy * dy);
    int32_t radius = 0;
    int32_t k = 0;
    get_radius_and_bezier_factor(radius_sq, &radius, &k);

    int32_t cx = scale_coord(x1);
    int32_t cy = scale_coord(y1);

    int32_t *p = plot_path_words(job_ws);
    int32_t y_bottom = cy - radius;

    *p++ = 2;
    *p++ = cx;
    *p++ = y_bottom;
    *p++ = 6;
    *p++ = cx + k;
    *p++ = y_bottom;
    *p++ = cx + radius;
    *p++ = cy - k;
    *p++ = cx + radius;
    *p++ = cy;
    *p++ = 6;
    *p++ = cx + radius;
    *p++ = cy + k;
    *p++ = cx + k;
    *p++ = cy + radius;
    *p++ = cx;
    *p++ = cy + radius;
    *p++ = 6;
    *p++ = cx - k;
    *p++ = cy + radius;
    *p++ = cx - radius;
    *p++ = cy + k;
    *p++ = cx - radius;
    *p++ = cy;
    *p++ = 6;
    *p++ = cx - radius;
    *p++ = cy - k;
    *p++ = cx - k;
    *p++ = y_bottom;
    *p++ = cx;
    *p++ = y_bottom;
    *p++ = 0;

    return plot_path_words(job_ws);
}

static const int32_t *plot_generate_ellipse_path(PDriverDPJobWorkspace *job_ws,
                                                 int32_t x2, int32_t y2,
                                                 int32_t x1, int32_t y1,
                                                 int32_t cx, int32_t cy) {
    int32_t r2 = scale_coord(x2);
    int32_t r3 = scale_coord(y2);
    int32_t r4 = scale_coord(x1);
    int32_t r6 = scale_coord(cx);
    int32_t r7 = scale_coord(cy);

    int32_t *path = plot_path_words(job_ws);

    path[1] = r4;
    path[29] = r4;
    path[2] = r7;
    path[16] = r7;
    path[30] = r7;
    path[8] = r2;
    path[7] = r3;
    path[9] = r3;
    path[12] = r3;

    r2 -= r6;
    r3 -= r7;
    r4 -= r6;

    int32_t r0 = plot_timesK(r3);
    int32_t r5 = r0 + r7;
    path[5] = r5;
    path[14] = r5;
    r5 = r7 - r0;
    path[19] = r5;
    path[28] = r5;
    r5 = r7 - r3;
    path[21] = r5;
    path[23] = r5;
    path[26] = r5;

    r5 = r6 - r4;
    path[15] = r5;
    r0 = plot_timesK(r2);
    int32_t r3_tmp = r5 - r0;
    path[18] = r3_tmp;
    r3_tmp = r5 + r0;
    path[13] = r3_tmp;
    r5 = r6 + r4;
    r3_tmp = r5 + r0;
    path[4] = r3_tmp;
    r3_tmp = r5 - r0;
    path[27] = r3_tmp;

    r5 = r6 - r2;
    path[22] = r5;
    r0 = plot_timesK(r4);
    r3_tmp = r5 - r0;
    path[20] = r3_tmp;
    r3_tmp = r5 + r0;
    path[25] = r3_tmp;
    r5 = r6 + r2;
    r3_tmp = r5 - r0;
    path[11] = r3_tmp;
    r3_tmp = r5 + r0;
    path[6] = r3_tmp;

    path[0] = 2;
    path[3] = 6;
    path[10] = 6;
    path[17] = 6;
    path[24] = 6;
    path[31] = 0;

    return path;
}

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

#if defined(RealDottedLines) && RealDottedLines
static _kernel_oserror *plot_generate_dot_dash(PDriverDPJobWorkspace *job_ws,
                                              CoreGlobalWorkspace *core_ws) {
    (void)core_ws;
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

    uint32_t *pattern_words = (uint32_t *)(void *)job_ws->job_dashpattern;
    uint8_t *pattern_bytes = job_ws->job_dashpattern;

    job_ws->job_dashstyle = (uint32_t)(uintptr_t)pattern_words;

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
    uint32_t accum = 0;
    int state = 1; /* dot */

    for (uint32_t i = 0; i < length; ++i) {
        int bit = (bits >> 63) & 1;
        bits <<= 1;
        if (bit == state) {
            accum += 0x200u;
        } else {
            count++;
            pattern_words[count] = accum;
            accum = 0x200u;
            state ^= 1;
        }
    }

    count++;
    pattern_words[count] = accum;
    pattern_words[0] = 0;
    if ((count & 1u) != 0u) {
        count++;
        pattern_words[count] = 0;
    }
    pattern_words[1] = count;

    return NULL;
}
#endif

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

static int32_t *plot_generate_arc_path(PDriverDPJobWorkspace *job_ws,
                                       int32_t x2, int32_t y2,
                                       int32_t x1, int32_t y1,
                                       int32_t cx, int32_t cy) {
    int32_t r2 = x2 - cx;
    int32_t r3 = y2 - cy;
    int32_t r4 = x1 - cx;
    int32_t r5 = y1 - cy;

    uint32_t radius_sq = (uint32_t)((int64_t)r4 * r4 + (int64_t)r5 * r5);
    uint32_t angle_sq = (uint32_t)((int64_t)r2 * r2 + (int64_t)r3 * r3);

    int32_t radius = 0;
    int32_t k_quarter = 0;
    get_radius_and_bezier_factor(radius_sq, &radius, &k_quarter);
    int32_t angle_len = (int32_t)SquareRoot(angle_sq);

    r2 = scale_coord(r2);
    r3 = scale_coord(r3);
    r4 = scale_coord(r4);
    r5 = scale_coord(r5);

    if (angle_len == 0) {
        r2 = r4;
        r3 = r5;
    } else {
        uint32_t lo = 0;
        uint32_t hi = 0;
        int32_t q = 0;

        full_multiply((uint32_t)r2, (uint32_t)radius, &lo, &hi);
        extended_divide((int32_t)hi, (int32_t)lo, (uint32_t)angle_len, &q, NULL);
        r2 = q;

        full_multiply((uint32_t)r3, (uint32_t)radius, &lo, &hi);
        extended_divide((int32_t)hi, (int32_t)lo, (uint32_t)angle_len, &q, NULL);
        r3 = q;

        if (r3 == 0) {
            r2 = radius;
        }
        if (r2 == 0) {
            r3 = radius;
        }
    }

    int32_t *path = plot_path_words(job_ws);
    *path++ = 2;
    *path++ = r4;
    *path++ = r5;

    int32_t bx = r2;
    int32_t by = r3;

    for (;;) {
        int32_t seg_x = bx;
        int32_t seg_y = by;

        int quad_a = plot_quadrant(r4, r5);
        int quad_b = plot_quadrant(bx, by);
        if (quad_a != quad_b) {
            plot_boundary_for_quadrant(quad_a, radius, &seg_x, &seg_y);
        } else if (plot_need_boundary(r4, r5, bx, by)) {
            plot_boundary_for_quadrant(quad_a, radius, &seg_x, &seg_y);
        }

        if (r4 == 0 || r5 == 0) {
            int32_t c1x = 0, c1y = 0, c2x = 0, c2y = 0;
            plot_quarter_controls(r4, r5, radius, k_quarter,
                                  &c1x, &c1y, &c2x, &c2y);
            *path++ = 6;
            *path++ = c1x;
            *path++ = c1y;
            *path++ = c2x;
            *path++ = c2y;
        } else {
            int32_t ax = r4 >> 8;
            int32_t ay = r5 >> 8;
            int32_t bxu = seg_x >> 8;
            int32_t byu = seg_y >> 8;

            int32_t r9 = (int32_t)((int64_t)radius_sq +
                                   (int64_t)ax * bxu +
                                   (int64_t)ay * byu);

            uint32_t lo = 0;
            uint32_t hi = 0;
            full_multiply((uint32_t)r9, radius_sq, &lo, &hi);
            uint64_t doubled = ((uint64_t)hi << 32) | lo;
            doubled <<= 1;

            uint32_t sqrt_val = BigSquareRoot((uint32_t)(doubled >> 32),
                                              (uint32_t)doubled);
            int32_t numerator = (int32_t)sqrt_val - r9;
            numerator <<= 2;

            int32_t cross = (int32_t)((int64_t)ax * byu - (int64_t)ay * bxu);
            if (cross == 0) {
                break;
            }
            if (cross < 0) {
                cross = -cross;
            }
            int32_t divisor = cross + (cross << 1);
            int32_t k = 0;
            divide_and_scale(numerator, divisor, &k);
            if (k < 0) {
                k = -k;
            }

            int64_t ky1 = (int64_t)k * (int64_t)r5;
            int64_t kx1 = (int64_t)k * (int64_t)r4;
            int32_t c1x = r4 - (int32_t)(ky1 >> 16);
            int32_t c1y = r5 + (int32_t)(kx1 >> 16);

            int64_t ky2 = (int64_t)k * (int64_t)seg_y;
            int64_t kx2 = (int64_t)k * (int64_t)seg_x;
            int32_t c2x = seg_x + (int32_t)(ky2 >> 16);
            int32_t c2y = seg_y - (int32_t)(kx2 >> 16);

            *path++ = 6;
            *path++ = c1x;
            *path++ = c1y;
            *path++ = c2x;
            *path++ = c2y;
        }

        *path++ = seg_x;
        *path++ = seg_y;

        r4 = seg_x;
        r5 = seg_y;
        if (r4 == bx && r5 == by) {
            break;
        }
    }

    int32_t *end = path;
    int32_t cx_scaled = scale_coord(cx);
    int32_t cy_scaled = scale_coord(cy);

    int32_t *ptr = plot_path_words(job_ws) + 1;
    if (ptr + 1 <= end) {
        ptr[0] += cx_scaled;
        ptr[1] += cy_scaled;
        ptr += 2;
    }
    while (ptr < end) {
        ptr += 1; /* skip command word */
        if (ptr + 1 > end) {
            break;
        }
        ptr[0] += cx_scaled;
        ptr[1] += cy_scaled;
        ptr += 2;
        if (ptr + 1 > end) {
            break;
        }
        ptr[0] += cx_scaled;
        ptr[1] += cy_scaled;
        ptr += 2;
        if (ptr + 1 > end) {
            break;
        }
        ptr[0] += cx_scaled;
        ptr[1] += cy_scaled;
        ptr += 2;
    }

    return end;
}

_kernel_oserror *plot_linebothends(int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    if (!core_ws || !core_ws->currentws) {
        return NULL;
    }
    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)core_ws->currentws;
    const int32_t *path = plot_generate_line_path(job_ws, x2, y2, x1, y1);
    return plot_strokeit(path, job_ws, core_ws);
}

_kernel_oserror *plot_linestartonly(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    plot_noend(&x2, &y2, x1, y1);
    return plot_linebothends(x2, y2, x1, y1, x0, y0, core_ws);
}

_kernel_oserror *plot_lineendonly(int32_t x2, int32_t y2,
                                 int32_t x1, int32_t y1,
                                 int32_t x0, int32_t y0,
                                 CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    plot_nostart(&x1, &y1, x2, y2);
    return plot_linebothends(x2, y2, x1, y1, x0, y0, core_ws);
}

_kernel_oserror *plot_linenoends(int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    plot_nostart(&x1, &y1, x2, y2);
    plot_noend(&x2, &y2, x1, y1);
    return plot_linebothends(x2, y2, x1, y1, x0, y0, core_ws);
}

_kernel_oserror *plot_line(int32_t x2, int32_t y2,
                          int32_t x1, int32_t y1,
                          int32_t x0, int32_t y0,
                          CoreGlobalWorkspace *core_ws) {
    return plot_linebothends(x2, y2, x1, y1, x0, y0, core_ws);
}

#if defined(RealDottedLines) && RealDottedLines
_kernel_oserror *plot_dottedbothends(int32_t x2, int32_t y2,
                                    int32_t x1, int32_t y1,
                                    int32_t x0, int32_t y0,
                                    CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    if (!core_ws || !core_ws->currentws) {
        return NULL;
    }
    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)core_ws->currentws;
    _kernel_oserror *err = plot_generate_dot_dash(job_ws, core_ws);
    if (err) {
        return err;
    }
    const int32_t *path = plot_generate_line_path(job_ws, x2, y2, x1, y1);
    err = plot_strokeit(path, job_ws, core_ws);
    job_ws->job_dashstyle = 0;
    return err;
}

_kernel_oserror *plot_dottedstartonly(int32_t x2, int32_t y2,
                                     int32_t x1, int32_t y1,
                                     int32_t x0, int32_t y0,
                                     CoreGlobalWorkspace *core_ws) {
    plot_noend(&x2, &y2, x1, y1);
    return plot_dottedbothends(x2, y2, x1, y1, x0, y0, core_ws);
}

_kernel_oserror *plot_dottedendonly(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreGlobalWorkspace *core_ws) {
    plot_nostart(&x1, &y1, x2, y2);
    return plot_dottedbothends(x2, y2, x1, y1, x0, y0, core_ws);
}

_kernel_oserror *plot_dottednoends(int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreGlobalWorkspace *core_ws) {
    plot_nostart(&x1, &y1, x2, y2);
    plot_noend(&x2, &y2, x1, y1);
    return plot_dottedbothends(x2, y2, x1, y1, x0, y0, core_ws);
}

_kernel_oserror *plot_dotted(int32_t x2, int32_t y2,
                            int32_t x1, int32_t y1,
                            int32_t x0, int32_t y0,
                            CoreGlobalWorkspace *core_ws) {
    return plot_dottedbothends(x2, y2, x1, y1, x0, y0, core_ws);
}
#endif

_kernel_oserror *plot_strokecircle(int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    if (!core_ws || !core_ws->currentws) {
        return NULL;
    }
    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)core_ws->currentws;
    const int32_t *path = plot_generate_circle_path(job_ws, x2, y2, x1, y1);
    return plot_strokeit(path, job_ws, core_ws);
}

_kernel_oserror *plot_fillcircle(int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    if (!core_ws || !core_ws->currentws) {
        return NULL;
    }
    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)core_ws->currentws;
    const int32_t *path = plot_generate_circle_path(job_ws, x2, y2, x1, y1);
    return plot_fillit(path, job_ws, core_ws);
}

_kernel_oserror *plot_strokearc(int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreGlobalWorkspace *core_ws) {
    if (!core_ws || !core_ws->currentws) {
        return NULL;
    }
    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)core_ws->currentws;
    int32_t *end = plot_generate_arc_path(job_ws, x2, y2, x1, y1, x0, y0);
    *end = 0;
    return plot_strokeit(plot_path_words(job_ws), job_ws, core_ws);
}

_kernel_oserror *plot_fillchord(int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreGlobalWorkspace *core_ws) {
    if (!core_ws || !core_ws->currentws) {
        return NULL;
    }
    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)core_ws->currentws;
    int32_t *end = plot_generate_arc_path(job_ws, x2, y2, x1, y1, x0, y0);
    *end++ = 5;
    *end++ = 0;
    return plot_fillit(plot_path_words(job_ws), job_ws, core_ws);
}

_kernel_oserror *plot_fillsector(int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreGlobalWorkspace *core_ws) {
    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)core_ws->currentws;
    int32_t *end = plot_generate_arc_path(job_ws, x2, y2, x1, y1, x0, y0);
    *end++ = 8;
    *end++ = scale_coord(x0);
    *end++ = scale_coord(y0);
    *end++ = 5;
    *end++ = 0;
    return plot_fillit(plot_path_words(job_ws), job_ws, core_ws);
}

_kernel_oserror *plot_strokeellipse(int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreGlobalWorkspace *core_ws) {
    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)core_ws->currentws;
    const int32_t *path = plot_generate_ellipse_path(job_ws, x2, y2, x1, y1, x0, y0);
    return plot_strokeit(path, job_ws, core_ws);
}

_kernel_oserror *plot_fillellipse(int32_t x2, int32_t y2,
                                 int32_t x1, int32_t y1,
                                 int32_t x0, int32_t y0,
                                 CoreGlobalWorkspace *core_ws) {
    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)core_ws->currentws;
    const int32_t *path = plot_generate_ellipse_path(job_ws, x2, y2, x1, y1, x0, y0);
    return plot_fillit(path, job_ws, core_ws);
}

_kernel_oserror *plot_parallelogram(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreGlobalWorkspace *core_ws) {
    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)core_ws->currentws;
    int32_t *path = plot_path_words(job_ws);

    int32_t sx0 = scale_coord(x0);
    int32_t sy0 = scale_coord(y0);
    int32_t sx1 = scale_coord(x1);
    int32_t sy1 = scale_coord(y1);
    int32_t sx2 = scale_coord(x2);
    int32_t sy2 = scale_coord(y2);

    int32_t last_x = sx0 + sx2 - sx1;
    int32_t last_y = sy0 + sy2 - sy1;

    path[0] = 2;
    path[1] = sx0;
    path[2] = sy0;
    path[3] = 8;
    path[4] = sx1;
    path[5] = sy1;
    path[6] = 8;
    path[7] = sx2;
    path[8] = sy2;
    path[9] = 5;
    path[10] = last_x;
    path[11] = last_y;
    path[12] = 0;

    return plot_fillit(path, job_ws, core_ws);
}

_kernel_oserror *plot_rectangle(int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)core_ws->currentws;
    int32_t *path = plot_path_words(job_ws);

    int32_t sx1 = scale_coord(x1);
    int32_t sy1 = scale_coord(y1);
    int32_t sx2 = scale_coord(x2);
    int32_t sy2 = scale_coord(y2);

    path[0] = 2;
    path[1] = sx1;
    path[2] = sy1;
    path[3] = 8;
    path[4] = sx2;
    path[5] = sy1;
    path[6] = 8;
    path[7] = sx2;
    path[8] = sy2;
    path[9] = 5;
    path[10] = sx1;
    path[11] = sy2;
    path[12] = 0;

    return plot_fillit(path, job_ws, core_ws);
}

_kernel_oserror *plot_triangle(int32_t x2, int32_t y2,
                              int32_t x1, int32_t y1,
                              int32_t x0, int32_t y0,
                              CoreGlobalWorkspace *core_ws) {
    PDriverDPJobWorkspace *job_ws = (PDriverDPJobWorkspace *)core_ws->currentws;
    int32_t *path = plot_path_words(job_ws);

    int32_t sx0 = scale_coord(x0);
    int32_t sy0 = scale_coord(y0);
    int32_t sx1 = scale_coord(x1);
    int32_t sy1 = scale_coord(y1);
    int32_t sx2 = scale_coord(x2);
    int32_t sy2 = scale_coord(y2);

    path[0] = 2;
    path[1] = sx0;
    path[2] = sy0;
    path[3] = 8;
    path[4] = sx1;
    path[5] = sy1;
    path[6] = 5;
    path[7] = sx2;
    path[8] = sy2;
    path[9] = 0;

    return plot_fillit(path, job_ws, core_ws);
}

_kernel_oserror *plot_point(int32_t x2, int32_t y2,
                           int32_t x1, int32_t y1,
                           int32_t x0, int32_t y0,
                           CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    x2 -= 1;
    y2 -= 1;
    x1 = x2 + 2;
    y1 = y2 + 2;
    return plot_rectangle(x1, y1, x2, y2, 0, 0, core_ws);
}

_kernel_oserror *plot_fillclipbox(CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    if ((core_job_ws->disabled & disabled_nullclip) != 0u) {
        return NULL;
    }
    return vdu_counted_string(core_ws, plot_clgstring);
}
