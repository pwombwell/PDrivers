#include "Core/PDriver.h"
#include "Plot.h"

#include "Colour.h"
#include "Output.h"
#include "PDriverPDF.h"
#include "Private.h"

#include "Core/Device.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <stddef.h>

static int32_t plot_x(const Point<OS::Unit>& point)
{
    return point.x.raw();
}

static int32_t plot_y(const Point<OS::Unit>& point)
{
    return point.y.raw();
}

static inline int32_t pdf_units(int32_t value) {
    return value;
}

static MyError pdf_moveto(int32_t x,
                                  int32_t y,
                            Output& output)
{
    MyError err = output.writeSpace(pdf_units(x));
    if (err) {
        return err;
    }
    err = output.writeSpace(pdf_units(y));
    if (err) {
        return err;
    }
    return output.write("m\n");
}

static MyError pdf_lineto(int32_t x,
                                  int32_t y,
                            Output& output)
{
    MyError err = output.writeSpace(pdf_units(x));
    if (err) {
        return err;
    }
    err = output.writeSpace(pdf_units(y));
    if (err) {
        return err;
    }
    return output.write("l\n");
}

static MyError pdf_closepath(Output& output)
{
    return output.write("h\n");
}

static MyError pdf_stroke(Output& output)
{
    return output.write("S\n");
}

static MyError pdf_fill(Output& output)
{
    return output.write("f\n");
}

static MyError pdf_rect(const IntRect& rect,
                         Output& output)
{
    MyError err = output.writeSpace(pdf_units(rect.x0));
    if (err != nullptr) {
        return err;
    }
    err = output.writeSpace(pdf_units(rect.y0));
    if (err != nullptr) {
        return err;
    }
    err = output.writeSpace(pdf_units(rect.width()));
    if (err != nullptr) {
        return err;
    }
    err = output.writeSpace(pdf_units(rect.height()));
    if (err != nullptr) {
        return err;
    }

    return output.write("re\n");
}

static MyError pdf_rect(const Rect<OS::Unit>& rect,
                        Output& output)
{
    MyError err = output.writeSpace(pdf_units(rect.x0.raw()));
    if (err != nullptr) {
        return err;
    }
    err = output.writeSpace(pdf_units(rect.y0.raw()));
    if (err != nullptr) {
        return err;
    }
    err = output.writeSpace(pdf_units(rect.width().raw()));
    if (err != nullptr) {
        return err;
    }
    err = output.writeSpace(pdf_units(rect.height().raw()));
    if (err != nullptr) {
        return err;
    }

    return output.write("re\n");
}

static MyError pdf_rect(int32_t x,
                                int32_t y,
                                int32_t w,
                                int32_t h,
                         Output& output)
{
    IntRect rect(x, y, x + w, y + h);

    return pdf_rect(rect, output);
}

static MyError pdf_output_fixed24_8_space(int32_t value,
                                          Output& output)
{
    MyError err;
    
    if ((err = output.writeReal(value, 256)) != nullptr)
        return err;

    return output.write(' ');
}

static MyError pdf_moveto_24_8(int32_t x_24_8,
                                        int32_t y_24_8,
                                Output& output)
{
    MyError err;
    
    if ((err = pdf_output_fixed24_8_space(x_24_8, output)) != nullptr)
        return err;
    if ((err = pdf_output_fixed24_8_space(y_24_8, output)) != nullptr)
        return err;

    return output.write("m\n");
}

static MyError pdf_lineto_24_8(int32_t x_24_8,
                                        int32_t y_24_8,
                                Output& output)
{
    MyError err;
    
    if ((err = pdf_output_fixed24_8_space(x_24_8, output)) != nullptr)
        return err;
    if ((err = pdf_output_fixed24_8_space(y_24_8, output)) != nullptr)
        return err;

    return output.write("l\n");
}

static MyError pdf_curveto_24_8(int32_t c1x_24_8,
                                         int32_t c1y_24_8,
                                         int32_t c2x_24_8,
                                         int32_t c2y_24_8,
                                         int32_t ex_24_8,
                                         int32_t ey_24_8,
                                  Output& output)
{
    MyError err;
    
    if ((err = pdf_output_fixed24_8_space(c1x_24_8, output)) != nullptr)
        return err;
    if ((err = pdf_output_fixed24_8_space(c1y_24_8, output)) != nullptr)
        return err;
    if ((err = pdf_output_fixed24_8_space(c2x_24_8, output)) != nullptr)
        return err;
    if ((err = pdf_output_fixed24_8_space(c2y_24_8, output)) != nullptr)
        return err;
    if ((err = pdf_output_fixed24_8_space(ex_24_8, output)) != nullptr)
        return err;
    if ((err = pdf_output_fixed24_8_space(ey_24_8, output)) != nullptr)
        return err;
        
    return output.write("c\n");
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

static int32_t divide_and_scale(int32_t value, int32_t divisor) {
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

static MyError plot_output_circle_path(int32_t edge_x,
                                               int32_t edge_y,
                                               int32_t centre_x,
                                               int32_t centre_y,
                                        Output& output)
{
    int32_t dx = centre_x - edge_x;
    int32_t dy = centre_y - edge_y;
    uint64_t radius_sq_64 = (uint64_t)((int64_t)dx * dx + (int64_t)dy * dy);
    uint32_t radius_sq = (radius_sq_64 > 0xFFFFFFFFull) ? 0xFFFFFFFFu : (uint32_t)radius_sq_64;
    int32_t radius = plot_square_root_scaled(radius_sq);
    if (radius <= 0) {
        return pdf_moveto(centre_x, centre_y, output);
    }
    int32_t k = plot_timesK(radius);

    int32_t cx = plot_scale_coord(centre_x);
    int32_t cy = plot_scale_coord(centre_y);
    int32_t y_bottom = cy - radius;

    MyError err = pdf_moveto_24_8(cx, y_bottom, output);
    if (err) {
        return err;
    }
    err = pdf_curveto_24_8(cx + k, y_bottom,
                           cx + radius, cy - k,
                           cx + radius, cy, output);
    if (err) {
        return err;
    }
    err = pdf_curveto_24_8(cx + radius, cy + k,
                           cx + k, cy + radius,
                           cx, cy + radius, output);
    if (err) {
        return err;
    }
    err = pdf_curveto_24_8(cx - k, cy + radius,
                           cx - radius, cy + k,
                           cx - radius, cy, output);
    if (err) {
        return err;
    }
    return pdf_curveto_24_8(cx - radius, cy - k,
                            cx - k, y_bottom,
                            cx, y_bottom, output);
}

static MyError plot_output_arc_path(int32_t end_x,
                                            int32_t end_y,
                                            int32_t start_x,
                                            int32_t start_y,
                                            int32_t centre_x,
                                            int32_t centre_y,
                                    Output& output)
{
    int32_t vx_end = end_x - centre_x;
    int32_t vy_end = end_y - centre_y;
    int32_t vx_start = start_x - centre_x;
    int32_t vy_start = start_y - centre_y;

    uint64_t radius_sq_64 = (uint64_t)((int64_t)vx_start * vx_start +
                                       (int64_t)vy_start * vy_start);
    uint32_t radius_sq = (radius_sq_64 > 0xFFFFFFFFull) ? 0xFFFFFFFFu : (uint32_t)radius_sq_64;
    int32_t radius = plot_square_root_scaled(radius_sq);
    if (radius <= 0) {
        return pdf_moveto(start_x, start_y, output);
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
    MyError err = pdf_moveto_24_8(cx + ax, cy + ay, output);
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
            int32_t k = divide_and_scale(numerator, divisor);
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
                               cx + seg_x, cy + seg_y, output);
        if (err) {
            return err;
        }

        ax = seg_x;
        ay = seg_y;
        if (ax == bx && ay == by) {
            break;
        }
    }

    return nullptr;
}

static MyError plot_output_ellipse_path(int32_t x2,
                                                int32_t y2,
                                                int32_t x1,
                                                int32_t y1,
                                                int32_t cx,
                                                int32_t cy,
                                        Output& output)
{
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

    MyError err = pdf_moveto_24_8(p1x, p1y, output);
    if (err) {
        return err;
    }
    err = pdf_curveto_24_8(c45x, c45y,
                           c0b, p8y,
                           p8x, p8y, output);
    if (err) {
        return err;
    }
    err = pdf_curveto_24_8(c0a, p8y,
                           c135x, c45y,
                           left_x, r7, output);
    if (err) {
        return err;
    }
    err = pdf_curveto_24_8(c225x, c315y,
                           c180a, py_min,
                           far_left, py_min, output);
    if (err) {
        return err;
    }
    return pdf_curveto_24_8(c180b, py_min,
                            c315x, c315y,
                            p1x, p1y, output);
}
static MyError plot_setup2points(int32_t x2, int32_t y2,
                                         int32_t x1, int32_t y1,
                                         CoreWS& ws)
{
    JobWS& job = *(JobWS *)ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    Output output(job);
    MyError err = nullptr;
#if PSCoordSpeedUps
    err = ensure_OScoords(output, job);
    if (err) {
        return err;
    }
    err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif
    (void)x2;
    (void)y2;
    (void)x1;
    (void)y1;
    return nullptr;
}

static MyError plot_setup3points(int32_t x2, int32_t y2,
                                         int32_t x1, int32_t y1,
                                         int32_t x0, int32_t y0,
                                         CoreWS& ws)
{
    JobWS& job = *(JobWS *)ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    Output output(job);
    MyError err = nullptr;
#if PSCoordSpeedUps
    err = ensure_OScoords(output, job);
    if (err) {
        return err;
    }
    err = colour_ensure(ws);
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
    return nullptr;
}

static MyError plot_setupcircle(int32_t x2, int32_t y2,
                                        int32_t x1, int32_t y1,
                                        CoreWS& ws)
{
    JobWS& job = *(JobWS *)ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    Output output(job);
    MyError err = nullptr;
#if PSCoordSpeedUps
    err = ensure_OScoords(output, job);
    if (err) {
        return err;
    }
    err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif
    (void)x2;
    (void)y2;
    (void)x1;
    (void)y1;
    return nullptr;
}

static MyError plot_setuparc(int32_t x2, int32_t y2,
                                     int32_t x1, int32_t y1,
                                     int32_t x0, int32_t y0,
                                     CoreWS& ws)
{
    JobWS& job = *(JobWS *)ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    Output output(job);
    MyError err = nullptr;
#if PSCoordSpeedUps
    err = ensure_OScoords(output, job);
    if (err) {
        return err;
    }
    err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif
    return nullptr;
}

static MyError plot_setupellipse(int32_t x2, int32_t y2,
                                         int32_t x1, int32_t y1,
                                         int32_t x0, int32_t y0,
                                         CoreWS& ws)
{
    JobWS *ps_job_ws = (JobWS *)ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    Output output(*ps_job_ws);
    MyError err = nullptr;
#if PSCoordSpeedUps
    err = ensure_OScoords(output, *ps_job_ws);
    if (err) {
        return err;
    }
    err = colour_ensure(ws);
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
    return nullptr;
}

static MyError plot_line_common(int32_t x2, int32_t y2,
                                        int32_t x1, int32_t y1,
                                        CoreWS& ws)
{
    MyError err = plot_setup2points(x2, y2, x1, y1, ws);
    if (err) {
        return err;
    }

    Output output(*(JobWS *)ws.currentJob());
    err = pdf_moveto(x1, y1, output);
    if (err) {
        return err;
    }
    err = pdf_lineto(x2, y2, output);
    if (err) {
        return err;
    }
    return pdf_stroke(output);
}

MyError plot_linebothends(int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreWS& ws)
{
    (void)x0;
    (void)y0;
    return plot_line_common(x2, y2, x1, y1, ws);
}

MyError plot_linestartonly(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreWS& ws)
{
    (void)x0;
    (void)y0;
    return plot_line_common(x2, y2, x1, y1, ws);
}

MyError plot_lineendonly(int32_t x2, int32_t y2,
                                 int32_t x1, int32_t y1,
                                 int32_t x0, int32_t y0,
                                 CoreWS& ws)
{
    (void)x0;
    (void)y0;
    return plot_line_common(x2, y2, x1, y1, ws);
}

MyError plot_linenoends(int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreWS& ws)
{
    (void)x0;
    (void)y0;
    return plot_line_common(x2, y2, x1, y1, ws);
}

MyError plot_line(int32_t x2, int32_t y2,
                          int32_t x1, int32_t y1,
                          int32_t x0, int32_t y0,
                          CoreWS& ws)
{
    (void)x0;
    (void)y0;
    return plot_line_common(x2, y2, x1, y1, ws);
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

static MyError plot_generate_dot_dash(int32_t *dash_values,
                                              uint32_t *dash_count_out) {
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
    return nullptr;
}

static MyError plot_emit_dash_pattern(const int32_t *dash_values,
                                              uint32_t dash_count,
                                      Output& output)
{
    MyError err = output.write("[ ");
    if (err) {
        return err;
    }

    for (uint32_t i = 0; i < dash_count; ++i) {
        err = output.writeReal(dash_values[i], 256);
        if (err) {
            return err;
        }
        err = output.write(' ');
        if (err) {
            return err;
        }
    }

    return output.write("] 0 d\n");
}

MyError plot_dottedbothends(int32_t x2, int32_t y2,
                                    int32_t x1, int32_t y1,
                                    int32_t x0, int32_t y0,
                                    CoreWS& ws)
{
    (void)x0;
    (void)y0;
    MyError err = plot_setup2points(x2, y2, x1, y1, ws);
    if (err) {
        return err;
    }

    Output output(*(JobWS *)ws.currentJob());

    int32_t dash_values[66];
    uint32_t dash_count = 0;
    err = plot_generate_dot_dash(dash_values, &dash_count);
    if (err) {
        return err;
    }

    err = output.write("q\n");
    if (err) {
        return err;
    }

    err = plot_emit_dash_pattern(dash_values, dash_count, output);
    if (err) {
        return err;
    }

    err = pdf_moveto(x1, y1, output);
    if (err) {
        return err;
    }
    err = pdf_lineto(x2, y2, output);
    if (err) {
        return err;
    }
    err = pdf_stroke(output);
    if (err) {
        return err;
    }

    return output.write("Q\n");
}

MyError plot_dottedstartonly(int32_t x2, int32_t y2,
                                     int32_t x1, int32_t y1,
                                     int32_t x0, int32_t y0,
                                     CoreWS& ws)
{
    (void)x0;
    (void)y0;
    plot_noend(&x2, &y2, x1, y1);
    return plot_dottedbothends(x2, y2, x1, y1, x0, y0,
                               ws);
}

MyError plot_dottedendonly(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreWS& ws)
{
    (void)x0;
    (void)y0;
    plot_nostart(&x1, &y1, x2, y2);
    return plot_dottedbothends(x2, y2, x1, y1, x0, y0,
                               ws);
}

MyError plot_dottednoends(int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreWS& ws)
{
    (void)x0;
    (void)y0;
    plot_nostart(&x1, &y1, x2, y2);
    plot_noend(&x2, &y2, x1, y1);
    return plot_dottedbothends(x2, y2, x1, y1, x0, y0,
                               ws);
}

MyError plot_dotted(int32_t x2, int32_t y2,
                            int32_t x1, int32_t y1,
                            int32_t x0, int32_t y0,
                            CoreWS& ws)
{
    return plot_dottedbothends(x2, y2, x1, y1, x0, y0,
                               ws);
}
#endif

MyError plot_point(int32_t x2, int32_t y2,
                           int32_t x1, int32_t y1,
                           int32_t x0, int32_t y0,
                           CoreWS& ws)
{
    (void)x1;
    (void)y1;
    (void)x0;
    (void)y0;

    JobWS& job = *(JobWS *)ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    Output output(job);
    MyError err = nullptr;
#if PSCoordSpeedUps
    err = ensure_OScoords(output, job);
    if (err) {
        return err;
    }
    err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif

    err = pdf_moveto(x2, y2, output);
    if (err) {
        return err;
    }
    err = pdf_lineto(x2 + 1, y2, output);
    if (err) {
        return err;
    }
    return pdf_stroke(output);
}

MyError plot_triangle(int32_t x2, int32_t y2,
                              int32_t x1, int32_t y1,
                              int32_t x0, int32_t y0,
                              CoreWS& ws)
{
    MyError err = plot_setup3points(x2, y2, x1, y1, x0, y0,
                                            ws);
    if (err) {
        return err;
    }

    Output output(*(JobWS *)ws.currentJob());
    err = pdf_moveto(x0, y0, output);
    if (err) {
        return err;
    }
    err = pdf_lineto(x1, y1, output);
    if (err) {
        return err;
    }
    err = pdf_lineto(x2, y2, output);
    if (err) {
        return err;
    }
    err = pdf_closepath(output);
    if (err) {
        return err;
    }
    return pdf_stroke(output);
}

MyError plot_rectangle(int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreWS& ws)
{
    (void)x0;
    (void)y0;
    MyError err;
    if ((err = plot_setup2points(x2, y2, x1, y1, ws)) != nullptr)
        return err;

    Output output(*(JobWS *)ws.currentJob());

    int32_t left = (x2 < x1) ? x2 : x1;
    int32_t bottom = (y2 < y1) ? y2 : y1;
    int32_t width = (x2 < x1) ? (x1 - x2) : (x2 - x1);
    int32_t height = (y2 < y1) ? (y1 - y2) : (y2 - y1);

    if ((err = pdf_rect(left, bottom, width, height, output)) != nullptr)
        return err;

    return pdf_stroke(output);
}

MyError plot_parallelogram(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreWS& ws)
{
    MyError err;
    
    if ((err = plot_setup3points(x2, y2, x1, y1, x0, y0, ws)) != nullptr)
        return err;

    Output output(*(JobWS *)ws.currentJob());

    int32_t dx = x2 - x0;
    int32_t dy = y2 - y0;
    int32_t x3 = x1 + dx;
    int32_t y3 = y1 + dy;

    if ((err = pdf_moveto(x0, y0, output)) != nullptr)
        return err;
    if ((err = pdf_lineto(x1, y1, output)) != nullptr)
        return err;
    if ((err = pdf_lineto(x3, y3, output)) != nullptr)
        return err;
    if ((err = pdf_lineto(x2, y2, output)) != nullptr)
        return err;
    if ((err = pdf_closepath(output)) != nullptr)
        return err;

    return pdf_stroke(output);
}

MyError plot_strokecircle(int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreWS& ws)
{
    (void)x0;
    (void)y0;
    MyError err = plot_setupcircle(x2, y2, x1, y1,
                                           ws);
    if (err) {
        return err;
    }

    Output output(*(JobWS *)ws.currentJob());
    err = plot_output_circle_path(x2, y2, x1, y1, output);
    if (err) {
        return err;
    }
    err = pdf_closepath(output);
    if (err) {
        return err;
    }
    return pdf_stroke(output);
}

MyError plot_fillcircle(int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreWS& ws)
{
    (void)x0;
    (void)y0;
    MyError err = plot_setupcircle(x2, y2, x1, y1,
                                           ws);
    if (err) {
        return err;
    }

    Output output(*(JobWS *)ws.currentJob());
    err = plot_output_circle_path(x2, y2, x1, y1, output);
    if (err) {
        return err;
    }
    err = pdf_closepath(output);
    if (err) {
        return err;
    }
    return pdf_fill(output);
}

MyError plot_strokearc(int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreWS& ws)
{
    MyError err = plot_setuparc(x2, y2, x1, y1, x0, y0,
                                        ws);
    if (err) {
        return err;
    }

    Output output(*(JobWS *)ws.currentJob());
    err = plot_output_arc_path(x2, y2, x1, y1, x0, y0, output);
    if (err) {
        return err;
    }
    return pdf_stroke(output);
}

MyError plot_fillchord(int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreWS& ws)
{
    MyError err = plot_setuparc(x2, y2, x1, y1, x0, y0,
                                        ws);
    if (err) {
        return err;
    }

    Output output(*(JobWS *)ws.currentJob());
    err = plot_output_arc_path(x2, y2, x1, y1, x0, y0, output);
    if (err) {
        return err;
    }
    err = pdf_closepath(output);
    if (err) {
        return err;
    }
    return pdf_fill(output);
}

MyError plot_fillsector(int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreWS& ws)
{
    MyError err = plot_setuparc(x2, y2, x1, y1, x0, y0,
                                        ws);
    if (err) {
        return err;
    }

    Output output(*(JobWS *)ws.currentJob());
    err = plot_output_arc_path(x2, y2, x1, y1, x0, y0, output);
    if (err) {
        return err;
    }
    err = pdf_lineto(x0, y0, output);
    if (err) {
        return err;
    }
    err = pdf_closepath(output);
    if (err) {
        return err;
    }
    return pdf_fill(output);
}

MyError plot_strokeellipse(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreWS& ws)
{
    MyError err = plot_setupellipse(x2, y2, x1, y1, x0, y0,
                                            ws);
    if (err) {
        return err;
    }

    Output output(*(JobWS *)ws.currentJob());
    err = plot_output_ellipse_path(x2, y2, x1, y1, x0, y0, output);
    if (err) {
        return err;
    }
    err = pdf_closepath(output);
    if (err) {
        return err;
    }
    return pdf_stroke(output);
}

MyError plot_fillellipse(int32_t x2, int32_t y2,
                                 int32_t x1, int32_t y1,
                                 int32_t x0, int32_t y0,
                                 CoreWS& ws)
{
    MyError err = plot_setupellipse(x2, y2, x1, y1, x0, y0,
                                            ws);
    if (err) {
        return err;
    }

    Output output(*(JobWS *)ws.currentJob());
    err = plot_output_ellipse_path(x2, y2, x1, y1, x0, y0, output);
    if (err) {
        return err;
    }
    err = pdf_closepath(output);
    if (err) {
        return err;
    }
    return pdf_fill(output);
}

MyError plot_fillclipbox(CoreJobWS& coreJob)
{
    const Rect<OS::Unit>& graphicsWindow = coreJob.graphicswindow;
    if (graphicsWindow.isEmpty()) {
        return nullptr;
    }

    Output output(toJobWS(coreJob));
    MyError err = pdf_rect(graphicsWindow, output);
    if (err) {
        return err;
    }
    return pdf_fill(output);
}

MyError plot_linebothends(const Point<OS::Unit>& p0,
                          const Point<OS::Unit>& p1,
                          const Point<OS::Unit>& p2,
                          CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_linebothends(plot_x(p0), plot_y(p0),
                             plot_x(p1), plot_y(p1),
                             plot_x(p2), plot_y(p2),
                             ws);
}

MyError plot_linestartonly(const Point<OS::Unit>& p0,
                           const Point<OS::Unit>& p1,
                           const Point<OS::Unit>& p2,
                           CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_linestartonly(plot_x(p0), plot_y(p0),
                              plot_x(p1), plot_y(p1),
                              plot_x(p2), plot_y(p2),
                              ws);
}

MyError plot_lineendonly(const Point<OS::Unit>& p0,
                         const Point<OS::Unit>& p1,
                         const Point<OS::Unit>& p2,
                         CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_lineendonly(plot_x(p0), plot_y(p0),
                            plot_x(p1), plot_y(p1),
                            plot_x(p2), plot_y(p2),
                            ws);
}

MyError plot_linenoends(const Point<OS::Unit>& p0,
                        const Point<OS::Unit>& p1,
                        const Point<OS::Unit>& p2,
                        CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_linenoends(plot_x(p0), plot_y(p0),
                           plot_x(p1), plot_y(p1),
                           plot_x(p2), plot_y(p2),
                           ws);
}

MyError plot_line(const Point<OS::Unit>& p0,
                  const Point<OS::Unit>& p1,
                  const Point<OS::Unit>& p2,
                  CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_line(plot_x(p0), plot_y(p0),
                     plot_x(p1), plot_y(p1),
                     plot_x(p2), plot_y(p2),
                     ws);
}

#if defined(RealDottedLines) && RealDottedLines
MyError plot_dottedbothends(const Point<OS::Unit>& p0,
                            const Point<OS::Unit>& p1,
                            const Point<OS::Unit>& p2,
                            CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_dottedbothends(plot_x(p0), plot_y(p0),
                               plot_x(p1), plot_y(p1),
                               plot_x(p2), plot_y(p2),
                               ws);
}

MyError plot_dottedstartonly(const Point<OS::Unit>& p0,
                             const Point<OS::Unit>& p1,
                             const Point<OS::Unit>& p2,
                             CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_dottedstartonly(plot_x(p0), plot_y(p0),
                                plot_x(p1), plot_y(p1),
                                plot_x(p2), plot_y(p2),
                                ws);
}

MyError plot_dottedendonly(const Point<OS::Unit>& p0,
                           const Point<OS::Unit>& p1,
                           const Point<OS::Unit>& p2,
                           CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_dottedendonly(plot_x(p0), plot_y(p0),
                              plot_x(p1), plot_y(p1),
                              plot_x(p2), plot_y(p2),
                              ws);
}

MyError plot_dottednoends(const Point<OS::Unit>& p0,
                          const Point<OS::Unit>& p1,
                          const Point<OS::Unit>& p2,
                          CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_dottednoends(plot_x(p0), plot_y(p0),
                             plot_x(p1), plot_y(p1),
                             plot_x(p2), plot_y(p2),
                             ws);
}

MyError plot_dotted(const Point<OS::Unit>& p0,
                    const Point<OS::Unit>& p1,
                    const Point<OS::Unit>& p2,
                    CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_dotted(plot_x(p0), plot_y(p0),
                       plot_x(p1), plot_y(p1),
                       plot_x(p2), plot_y(p2),
                       ws);
}
#endif

MyError plot_point(const Point<OS::Unit>& p0,
                   const Point<OS::Unit>& p1,
                   const Point<OS::Unit>& p2,
                   CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_point(plot_x(p0), plot_y(p0),
                      plot_x(p1), plot_y(p1),
                      plot_x(p2), plot_y(p2),
                      ws);
}

MyError plot_triangle(const Point<OS::Unit>& p0,
                      const Point<OS::Unit>& p1,
                      const Point<OS::Unit>& p2,
                      CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_triangle(plot_x(p0), plot_y(p0),
                         plot_x(p1), plot_y(p1),
                         plot_x(p2), plot_y(p2),
                         ws);
}

MyError plot_rectangle(const Point<OS::Unit>& p0,
                       const Point<OS::Unit>& p1,
                       const Point<OS::Unit>& p2,
                       CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_rectangle(plot_x(p0), plot_y(p0),
                          plot_x(p1), plot_y(p1),
                          plot_x(p2), plot_y(p2),
                          ws);
}

MyError plot_parallelogram(const Point<OS::Unit>& p0,
                           const Point<OS::Unit>& p1,
                           const Point<OS::Unit>& p2,
                           CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_parallelogram(plot_x(p0), plot_y(p0),
                              plot_x(p1), plot_y(p1),
                              plot_x(p2), plot_y(p2),
                              ws);
}

MyError plot_strokecircle(const Point<OS::Unit>& p0,
                          const Point<OS::Unit>& p1,
                          const Point<OS::Unit>& p2,
                          CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_strokecircle(plot_x(p0), plot_y(p0),
                             plot_x(p1), plot_y(p1),
                             plot_x(p2), plot_y(p2),
                             ws);
}

MyError plot_fillcircle(const Point<OS::Unit>& p0,
                        const Point<OS::Unit>& p1,
                        const Point<OS::Unit>& p2,
                        CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_fillcircle(plot_x(p0), plot_y(p0),
                           plot_x(p1), plot_y(p1),
                           plot_x(p2), plot_y(p2),
                           ws);
}

MyError plot_strokearc(const Point<OS::Unit>& p0,
                       const Point<OS::Unit>& p1,
                       const Point<OS::Unit>& p2,
                       CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_strokearc(plot_x(p0), plot_y(p0),
                          plot_x(p1), plot_y(p1),
                          plot_x(p2), plot_y(p2),
                          ws);
}

MyError plot_fillchord(const Point<OS::Unit>& p0,
                       const Point<OS::Unit>& p1,
                       const Point<OS::Unit>& p2,
                       CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_fillchord(plot_x(p0), plot_y(p0),
                          plot_x(p1), plot_y(p1),
                          plot_x(p2), plot_y(p2),
                          ws);
}

MyError plot_fillsector(const Point<OS::Unit>& p0,
                        const Point<OS::Unit>& p1,
                        const Point<OS::Unit>& p2,
                        CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_fillsector(plot_x(p0), plot_y(p0),
                           plot_x(p1), plot_y(p1),
                           plot_x(p2), plot_y(p2),
                           ws);
}

MyError plot_strokeellipse(const Point<OS::Unit>& p0,
                           const Point<OS::Unit>& p1,
                           const Point<OS::Unit>& p2,
                           CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_strokeellipse(plot_x(p0), plot_y(p0),
                              plot_x(p1), plot_y(p1),
                              plot_x(p2), plot_y(p2),
                              ws);
}

MyError plot_fillellipse(const Point<OS::Unit>& p0,
                         const Point<OS::Unit>& p1,
                         const Point<OS::Unit>& p2,
                         CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    return plot_fillellipse(plot_x(p0), plot_y(p0),
                            plot_x(p1), plot_y(p1),
                            plot_x(p2), plot_y(p2),
                            ws);
}
