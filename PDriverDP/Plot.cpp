#include "Core/PDriver.h"

#include "JobWS.h"
#include "Private.h"

#include "Core/Constants.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <stdint.h>

static const uint32_t joinstyles[2] = {0u, 0x10000u};

static const uint8_t plot_clgstring[] = {
    12, 25, 4, 0, 0, 0, 0, 25, (5 + 96), 255, 127, 255, 127
};

static inline int32_t Draw::fromOSUnit(int32_t value) {
    return (int32_t)((int64_t)value << 8);
}

static inline Draw::PathComponent* plot_path_words(JobWS& job)
{
    return job.plot().path();
}

static Draw::Matrix plot_builddrawmatrix(JobWS& job)
{
    Draw::Matrix matrix = Draw::Matrix::identity();
    matrix.translate(Draw::toDraw(job.usersoffset));

    return matrix;
}

static MyError plot_strokeit(const Draw::PathComponent* path,
                                     JobWS& job,
                                     CoreWS& ws)
{
    uint32_t flags = 0;
#if PrinterDrawBit
    flags |= (1u << 16);
#endif
    Draw::Matrix matrix = plot_builddrawmatrix(job);
    const uint32_t *dash = job.plot().dashStyle();
    return XDraw_Stroke(path, flags, &matrix, 0, 512, joinstyles, dash);
}

static MyError plot_fillit(const PathComponent *path,
                                   JobWS& job,
                                   CoreWS& ws)
{
    uint32_t flags = 0;
#if PrinterDrawBit
    flags |= (1u << 16);
#endif
    const Draw::Matrix matrix = plot_builddrawmatrix(job);
    MyError err = XDraw_Fill(path, flags, &matrix, 0);
    if (err) {
        return err;
    }
    return plot_strokeit(path, job, ws);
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

static const Draw::PathComponent* plot_generate_line_path(Point<OS::Unit> p0,
                                                Point<OS::Unit> p1,
                                                JobWS& job)
{
    Draw::PathComponent* path = plot_path_words(job);

    path[0] = Draw::DrawOp_Move;
    path[1] = Draw::fromOSUnit(p1.x);
    path[2] = Draw::fromOSUnit(y1);
    path[3] = Draw::DrawOp_Line;
    path[4] = Draw::fromOSUnit(x2);
    path[5] = Draw::fromOSUnit(y2);
    path[6] = Draw::DrawOp_End;

    return path;
}

static const Draw::PathComponent& plot_generate_circle_path(JobWS& job,
                                                Point<OS::Unit> p0,
                                                Point<OS::Unit> p1)
{
    int32_t dx = x1 - x2;
    int32_t dy = y1 - y2;
    uint32_t radius_sq = (uint32_t)((int64_t)dx * dx + (int64_t)dy * dy);
    int32_t radius = 0;
    int32_t k = 0;
    get_radius_and_bezier_factor(radius_sq, &radius, &k);

    int32_t cx = Draw::fromOSUnit(x1);
    int32_t cy = Draw::fromOSUnit(y1);

    Draw::PathComponent* path = plot_path_words(job);
    Draw::PathComponent* p = path;
    int32_t y_bottom = cy - radius;

    *p++ = Draw::DrawOp_Move;
    *p++ = cx;
    *p++ = y_bottom;
    *p++ = Draw::DrawOp_Bezier;
    *p++ = cx + k;
    *p++ = y_bottom;
    *p++ = cx + radius;
    *p++ = cy - k;
    *p++ = cx + radius;
    *p++ = cy;
    *p++ = Draw::DrawOp_Bezier;
    *p++ = cx + radius;
    *p++ = cy + k;
    *p++ = cx + k;
    *p++ = cy + radius;
    *p++ = cx;
    *p++ = cy + radius;
    *p++ = Draw::DrawOp_Bezier;
    *p++ = cx - k;
    *p++ = cy + radius;
    *p++ = cx - radius;
    *p++ = cy + k;
    *p++ = cx - radius;
    *p++ = cy;
    *p++ = Draw::DrawOp_Bezier;
    *p++ = cx - radius;
    *p++ = cy - k;
    *p++ = cx - k;
    *p++ = y_bottom;
    *p++ = cx;
    *p++ = y_bottom;
    *p++ = Draw::DrawOp_End;

    return plot_path_words(job);
}

static const Draw::PathComponent* plot_generate_ellipse_path(JobWS& job,
                                                 int32_t x2, int32_t y2,
                                                 int32_t x1, int32_t y1,
                                                 int32_t cx, int32_t cy) {
    int32_t r2 = Draw::fromOSUnit(x2);
    int32_t r3 = Draw::fromOSUnit(y2);
    int32_t r4 = Draw::fromOSUnit(x1);
    int32_t r6 = Draw::fromOSUnit(cx);
    int32_t r7 = Draw::fromOSUnit(cy);

    Draw::PathComponent* path = plot_path_words(job);
    Draw::PathComponent* p = &path;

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
static MyError plot_generate_dot_dash(JobWS& job,
                                              CoreWS& ws)
{
    (void)ws;
    uint32_t r0 = 163;
    uint32_t r1 = 242;
    uint32_t r2 = 65;
    MyError err = XOS_Byte(&r0, &r1, &r2);
    if (err) {
        return err;
    }

    uint32_t length = r2 & 0x3Fu;
    if (length == 0u) {
        length = 64u;
    }

    uint32_t *pattern_words = job.plot().dashPatternWords();
    uint8_t *pattern_bytes = job.plot().dashPatternBytes();

    job.plot().setDashStyle(pattern_words);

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

    return nullptr;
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
                                  Draw::Unit radius, Draw::Unit k,
                                  Point<Draw::Unit>& c1,
                                  Point<Draw::Unit>& c2) {
    if (ax != 0) {
        if (ax > 0) {
            c1.x = radius;
            c1.y = k;
            c2.x = k;
            c2.y = radius;
        } else {
            c1.x = -radius;
            c1.y = -k;
            c2.x = -k;
            c2.y = -radius;
        }
        return;
    }

    if (ay > 0) {
        c1.x = -k;
        c1.y = radius;
        c2.x = -radius;
        c2.y = k;
    } else {
        c1.x = k;
        c1.y = -radius;
        c2.x = radius;
        c2.y = -k;
    }
}

static PathComponent* plot_generate_arc_path(JobWS& job,
                                    Point<OS::Unit> p0,
                                    Point<OS::Unit> p1,
                                    Point<OS::Unit> c)
{
    OS::Unit r2 = p0.x - c.x;
    OS::Unit r3 = p0.y - c.y;
    OS::Unit r4 = p1.x - c.x;
    OS::Unit r5 = p1.y - c.y;

    uint32_t radius_sq = (uint32_t)((int64_t)r4 * r4 + (int64_t)r5 * r5);
    uint32_t angle_sq = (uint32_t)((int64_t)r2 * r2 + (int64_t)r3 * r3);

    Draw::Unit radius;
    Draw::Unit k_quarter;
    get_radius_and_bezier_factor(radius_sq, &radius, &k_quarter);
    int32_t angle_len = (int32_t)SquareRoot(angle_sq);

    r2 = Draw::fromOSUnit(r2);
    r3 = Draw::fromOSUnit(r3);
    r4 = Draw::fromOSUnit(r4);
    r5 = Draw::fromOSUnit(r5);

    if (angle_len == 0) {
        r2 = r4;
        r3 = r5;
    } else {
        uint32_t lo = 0;
        uint32_t hi = 0;
        int32_t q = 0;

        full_multiply((uint32_t)r2, (uint32_t)radius, &lo, &hi);
        extended_divide((int32_t)hi, (int32_t)lo, (uint32_t)angle_len, &q, nullptr);
        r2 = q;

        full_multiply((uint32_t)r3, (uint32_t)radius, &lo, &hi);
        extended_divide((int32_t)hi, (int32_t)lo, (uint32_t)angle_len, &q, nullptr);
        r3 = q;

        if (r3 == 0) {
            r2 = radius;
        }
        if (r2 == 0) {
            r3 = radius;
        }
    }

    Draw::PathComponent* path = plot_path_words(job);
    *path++ = Draw::DrawOp_Move;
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
            Point<Draw::Unit> c1, c2;
            plot_quarter_controls(r4, r5, radius, k_quarter, c1, c2);
            *path++ = Draw::DrawOp_Bezier;
            *path++ = c1.x;
            *path++ = c1.y;
            *path++ = c2.x;
            *path++ = c2.y;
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
    int32_t cx_scaled = Draw::fromOSUnit(cx);
    int32_t cy_scaled = Draw::fromOSUnit(cy);

    Draw::PathComponent* ptr = plot_path_words(job) + 1;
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

MyError plot_linebothends(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    if (!ws.currentws)
        return nullptr;

    JobWS& job = (JobWS *)ws.currentws;
    const int32_t *path = plot_generate_line_path(job, x2, y2, x1, y1);
    return plot_strokeit(path, job, ws);
}

MyError plot_linestartonly(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    (void)x0;
    (void)y0;
    plot_noend(&x2, &y2, x1, y1);
    return plot_linebothends(x2, y2, x1, y1, x0, y0, ws);
}

MyError plot_lineendonly(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    (void)x0;
    (void)y0;
    plot_nostart(&x1, &y1, x2, y2);
    return plot_linebothends(x2, y2, x1, y1, x0, y0, ws);
}

MyError plot_linenoends(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    (void)x0;
    (void)y0;
    plot_nostart(&x1, &y1, x2, y2);
    plot_noend(&x2, &y2, x1, y1);
    return plot_linebothends(x2, y2, x1, y1, x0, y0, ws);
}

MyError plot_line(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    return plot_linebothends(x2, y2, x1, y1, x0, y0, ws);
}

#if defined(RealDottedLines) && RealDottedLines
MyError plot_dottedbothends(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    (void)x0;
    (void)y0;
    if (!ws.currentws)
        return nullptr;

    JobWS& job = (JobWS *)ws.currentws;
    MyError err = plot_generate_dot_dash(job, ws);
    if (err) {
        return err;
    }
    const int32_t *path = plot_generate_line_path(job, x2, y2, x1, y1);
    err = plot_strokeit(path, job, ws);
    job.plot().clearDashStyle();
    return err;
}

MyError plot_dottedstartonly(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    plot_noend(&x2, &y2, x1, y1);
    return plot_dottedbothends(x2, y2, x1, y1, x0, y0, ws);
}

MyError plot_dottedendonly(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    plot_nostart(&x1, &y1, x2, y2);
    return plot_dottedbothends(x2, y2, x1, y1, x0, y0, ws);
}

MyError plot_dottednoends(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    plot_nostart(&x1, &y1, x2, y2);
    plot_noend(&x2, &y2, x1, y1);
    return plot_dottedbothends(x2, y2, x1, y1, x0, y0, ws);
}

MyError plot_dotted(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    return plot_dottedbothends(x2, y2, x1, y1, x0, y0, ws);
}
#endif

MyError plot_strokecircle(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    if (!ws.currentws)
        return nullptr;

    JobWS& job = (JobWS *)ws.currentws;
    const Draw::PathComponent* path = plot_generate_circle_path(job, p0, p1);
    return plot_strokeit(path, job, ws);
}

MyError plot_fillcircle(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    (void)x0;
    (void)y0;
    if (!ws.currentws)
        return nullptr;

    JobWS& job = (JobWS *)ws.currentws;
    const Draw::PathComponent* path = plot_generate_circle_path(job, x2, y2, x1, y1);
    return plot_fillit(path, job, ws);
}

MyError plot_strokearc(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    if (!ws.currentws)
        return nullptr;

    JobWS& job = (JobWS *)ws.currentws;
    PathComponent* end = plot_generate_arc_path(p0, p1, p2, job);
    *end = Draw::DrawOp_End;

    return plot_strokeit(plot_path_words(job), job, ws);
}

MyError plot_fillchord(const Point<OS::Unit>& p0, // new point.
                       const Point<OS::Unit>& p1, // old point.
                       const Point<OS::Unit>& p2, // older point.
                       CoreWS& ws)
{
    if (!ws.currentws)
        return nullptr;

    JobWS& job = (JobWS *)ws.currentws;
    Draw::PathComponent* end = plot_generate_arc_path(p0, p1, p2, job);
    *end++ = Draw::DrawOp_CloseSubPathLine;
    *end++ = Draw::DrawOp_End;
    return plot_fillit(plot_path_words(job), job, ws);
}

MyError plot_fillsector(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    JobWS& job = (JobWS *)ws.currentws;
    Draw::PathComponent* end = plot_generate_arc_path(p0, p1, p2, job);
    *end++ = 8;
    *end++ = Draw::fromOSUnit(x0);
    *end++ = Draw::fromOSUnit(y0);
    *end++ = 5;
    *end++ = 0;
    return plot_fillit(plot_path_words(job), job, ws);
}

MyError plot_strokeellipse(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    JobWS& job = (JobWS *)ws.currentws;
    const Draw::PathComponent* path = plot_generate_ellipse_path(job, x2, y2, x1, y1, x0, y0);
    return plot_strokeit(path, job, ws);
}

MyError plot_fillellipse(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    JobWS& job = (JobWS *)ws.currentws;
    const Draw::PathComponent* path = plot_generate_ellipse_path(job, x2, y2, x1, y1, x0, y0);
    return plot_fillit(path, job, ws);
}

MyError plot_parallelogram(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    JobWS& job = (JobWS *)ws.currentws;
    Draw::PathComponent* path = plot_path_words(job);

    int32_t sx0 = Draw::fromOSUnit(x0);
    int32_t sy0 = Draw::fromOSUnit(y0);
    int32_t sx1 = Draw::fromOSUnit(x1);
    int32_t sy1 = Draw::fromOSUnit(y1);
    int32_t sx2 = Draw::fromOSUnit(x2);
    int32_t sy2 = Draw::fromOSUnit(y2);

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

    return plot_fillit(path, job, ws);
}

MyError plot_rectangle(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    JobWS& job = (JobWS *)ws.currentws;
    Draw::PathComponent* path = plot_path_words(job);

    Draw::Point s0(Draw::fromOSUnit(p0));
    Draw::Point s1(Draw::fromOSUnit(p1));

    path[0] = Draw::DrawOp_Move;
    path[1] = s1.x;
    path[2] = s1.y;
    path[3] = Draw::DrawOp_Line;
    path[4] = s0.x;
    path[5] = s1.y;
    path[6] = Draw::DrawOp_Line;
    path[7] = s0.x;
    path[8] = s0.y;
    path[9] = Draw::DrawOp_CloseSubPathLine;
    path[10] = s1.x;
    path[11] = s0.y;
    path[12] = Draw::DrawOp_End;

    return plot_fillit(path, job, ws);
}

MyError plot_triangle(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    JobWS& job = (JobWS *)ws.currentws;
    Draw::PathComponent* path = plot_path_words(job);

    Draw::Point s0(Draw::fromOSUnit(p0));
    Draw::Point s1(Draw::fromOSUnit(p1));
    Draw::Point s2(Draw::fromOSUnit(p2));

    path[0] = Draw::DrawOp_Move;
    path[1] = s2.x;
    path[2] = s2.y;
    path[3] = Draw::DrawOp_Line;
    path[4] = s1.x;
    path[5] = s1.y;
    path[6] = Draw::DrawOp_Line;
    path[7] = s2.x;
    path[8] = s2.y;
    path[9] = Draw::DrawOp_CloseSubPathLine;

    return plot_fillit(path, job, ws);
}

// Plot a rectangle that fills a pixel.
MyError plot_point(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws)
{
    p0 -= Offset<OS::Unit>(1,1); // const failure
    p1 = p0 + Offset<OS::Unit>(2,2);

    x2 -= 1;
    y2 -= 1;
    x1 = x2 + 2;
    y1 = y2 + 2;
    return plot_rectangle(p1, p2, 0, 0, ws);
}

MyError plot_fillclipbox(CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    if ((core_job.disabled & Disabled_NullClip) != 0u) {
        return nullptr;
    }
    return vdu_counted_string(ws, plot_clgstring);
}
