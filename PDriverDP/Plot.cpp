#include "Core/PDriver.h"

#include "PlotDraw.h"

#include "JobWS.h"
#include "Private.h"

#include "Core/Constants.h"
#include "Core/Job.h"
#include "Core/OS.h"

#include <stdint.h>

static const uint32_t joinstyles[2] = {0u, 0x10000u};

static const uint8_t plot_clgstring[] = {
    12, 25, 4, 0, 0, 0, 0, 25, (5 + 96), 255, 127, 255, 127
};

static inline Draw::Path plot_path(JobWS& job)
{
    return job.plot().path();
}

static inline Draw::PathComponent*& plot_path_cursor(JobWS& job)
{
    return job.plot().pathCursor();
}

static Draw::Matrix plot_builddrawmatrix(JobWS& job)
{
    Draw::Matrix matrix = Draw::Matrix::identity();
    matrix.translate(Draw::fromOSUnit(job.usersoffset));
    return matrix;
}

static MyError plot_strokeit(Draw::Path path,
                             JobWS& job)
{
    uint32_t flags = 0;
#if PrinterDrawBit
    flags |= (1u << 16);
#endif

    Draw::Matrix matrix = plot_builddrawmatrix(job);
    const Draw::DashPattern* dash = job.plot().dashStyle();
    const Draw::CapJoin* capJoin = (const Draw::CapJoin*)(const void*)joinstyles;
    return XDraw_Stroke(path, flags, &matrix,
                        Draw::Unit::zero(), Draw::Unit::fromRaw(512),
                        capJoin, dash);
}

static MyError plot_fillonly(Draw::Path path,
                             JobWS& job)
{
    uint32_t flags = 0;
#if PrinterDrawBit
    flags |= (1u << 16);
#endif

    const Draw::Matrix matrix = plot_builddrawmatrix(job);
    return XDraw_Fill(path, flags, &matrix, Draw::Unit::zero());
}

static MyError plot_fillit(Draw::Path path,
                           JobWS& job)
{
    MyError err = plot_fillonly(path, job);
    if (err != nullptr)
        return err;

    return plot_strokeit(path, job);
}

MyError plot_draw_start(PlotDrawMode mode,
                        CoreJobWS& coreJob)
{
    (void)mode;
    JobWS& job = toJobWS(coreJob);
    job.plot().resetPathCursor();
    return nullptr;
}

MyError plot_draw_move(const Draw::Point& point,
                       CoreJobWS& coreJob)
{
    JobWS& job = toJobWS(coreJob);
    Draw::PathComponent*& path = plot_path_cursor(job);

    *path++ = Draw::DrawOp_Move;
    *path++ = point.x;
    *path++ = point.y;
    return nullptr;
}

MyError plot_draw_line(const Draw::Point& point,
                       CoreJobWS& coreJob)
{
    JobWS& job = toJobWS(coreJob);
    Draw::PathComponent*& path = plot_path_cursor(job);

    *path++ = Draw::DrawOp_Line;
    *path++ = point.x;
    *path++ = point.y;
    return nullptr;
}

MyError plot_draw_bezier(const Draw::Point& control1,
                         const Draw::Point& control2,
                         const Draw::Point& endPoint,
                         CoreJobWS& coreJob)
{
    JobWS& job = toJobWS(coreJob);
    Draw::PathComponent*& path = plot_path_cursor(job);

    *path++ = Draw::DrawOp_Bezier;
    *path++ = control1.x;
    *path++ = control1.y;
    *path++ = control2.x;
    *path++ = control2.y;
    *path++ = endPoint.x;
    *path++ = endPoint.y;
    return nullptr;
}

MyError plot_draw_close(CoreJobWS& coreJob)
{
    JobWS& job = toJobWS(coreJob);
    Draw::PathComponent*& path = plot_path_cursor(job);

    *path++ = Draw::DrawOp_CloseWithLine;
    return nullptr;
}

MyError plot_draw_finish(PlotDrawMode mode,
                         CoreJobWS& coreJob)
{
    JobWS& job = toJobWS(coreJob);
    Draw::PathComponent*& path = plot_path_cursor(job);

    *path = Draw::DrawOp_End;

    switch (mode) {
    case PlotDrawMode_Stroke:
        return plot_strokeit(plot_path(job), job);
    case PlotDrawMode_FillStroke:
        return plot_fillit(plot_path(job), job);
    case PlotDrawMode_FillOnly:
        return plot_fillonly(plot_path(job), job);
    }

    return nullptr;
}

static void plot_noend(Point<OS::Unit>& p0,
                       const Point<OS::Unit>& p1)
{
    if (p0.x < p1.x)
        p0.x += OS::Unit(2);
    else if (p0.x > p1.x)
        p0.x -= OS::Unit(2);

    if (p0.y < p1.y)
        p0.y += OS::Unit(2);
    else if (p0.y > p1.y)
        p0.y -= OS::Unit(2);
}

static void plot_nostart(Point<OS::Unit>& p1,
                         const Point<OS::Unit>& p0)
{
    if (p1.x < p0.x)
        p1.x += OS::Unit(2);
    else if (p1.x > p0.x)
        p1.x -= OS::Unit(2);

    if (p1.y < p0.y)
        p1.y += OS::Unit(2);
    else if (p1.y > p0.y)
        p1.y -= OS::Unit(2);
}

static MyError plot_dotted_path(const Point<OS::Unit>& p0,
                                const Point<OS::Unit>& p1,
                                CoreJobWS& coreJob)
{
    MyError err = plot_draw_move(Draw::fromOSUnit(p1), coreJob);
    if (err != nullptr)
        return err;

    return plot_draw_line(Draw::fromOSUnit(p0), coreJob);
}

#if defined(RealDottedLines) && RealDottedLines
static MyError plot_generate_dot_dash(JobWS& job)
{
    // read dot-dash length
    uint32_t r0 = 163;
    uint32_t r1 = 242;
    uint32_t r2 = 65;
    MyError err = XOS_Byte(&r0, &r1, &r2);
    if (err != nullptr)
        return err;

    uint32_t length = r2 & 0x3f;  // 6 bit length only
    if (length == 0)
        length = 64u;

    Draw::DashPattern* pattern = job.plot().dashPattern();
    Draw::Unit* elements = job.plot().dashPatternElements();
    job.plot().setDashStyle(pattern);

    // read character defn 6 (dot dash patttern)
    // Rather than use a 9-byte buffer, use a 3-word buffer and ignore the
    // first three bytes. This aligns the reads, and avoids over-reading,
    // which the original ARM code does (harmlessly, as it reuses a buffer).
    union {
        uint32_t w[3];
        uint8_t  b[3 * 4];
    } buffer;
    buffer.b[3] = 6;
    if ((err = XOS_Word(10, &buffer.b[3])) != nullptr)
        return err;

    uint64_t bits = ((uint64_t)buffer.w[2] << 32) | buffer.w[1];

    uint32_t count = 0;
    Draw::Unit accum = Draw::Unit(0);
    int state = 1; // dot

    for (uint32_t i = 0; i < length; ++i) {
        const int bit = (bits >> 63) & 1;
        bits <<= 1;
        if (bit == state) {
            accum += Draw::Unit(2);
        } else {
            elements[count++] = accum;
            accum = Draw::Unit(2);
            state ^= 1;
        }
    }

    elements[count++] = accum;

    pattern->m_startOffset = Draw::Unit(0); // always start at the beginning(!)
    if ((count & 1) != 0)       // even pattern length?
        elements[count++] = Draw::Unit(0);  // force realignment

    pattern->m_elementCount = count;

    return nullptr;
}

MyError plot_dottedbothends(const Point<OS::Unit>& p0,
                            const Point<OS::Unit>& p1,
                            const Point<OS::Unit>& p2,
                            CoreJobWS& coreJob)
{
    (void)p2;
    JobWS& job = toJobWS(coreJob);

    MyError err = plot_generate_dot_dash(job);
    if (err != nullptr)
        return err;
    if ((err = plot_draw_start(PlotDrawMode_Stroke, coreJob)) != nullptr)
        return err;
    if ((err = plot_dotted_path(p0, p1, coreJob)) != nullptr)
        return err;

    err = plot_draw_finish(PlotDrawMode_Stroke, coreJob);
    job.plot().clearDashStyle();
    return err;
}

MyError plot_dottedstartonly(const Point<OS::Unit>& p0,
                             const Point<OS::Unit>& p1,
                             const Point<OS::Unit>& p2,
                             CoreJobWS& coreJob)
{
    Point<OS::Unit> q0(p0);
    plot_noend(q0, p1);
    return plot_dottedbothends(q0, p1, p2, coreJob);
}

MyError plot_dottedendonly(const Point<OS::Unit>& p0,
                           const Point<OS::Unit>& p1,
                           const Point<OS::Unit>& p2,
                           CoreJobWS& coreJob)
{
    Point<OS::Unit> q1(p1);
    plot_nostart(q1, p0);
    return plot_dottedbothends(p0, q1, p2, coreJob);
}

MyError plot_dottednoends(const Point<OS::Unit>& p0,
                          const Point<OS::Unit>& p1,
                          const Point<OS::Unit>& p2,
                          CoreJobWS& coreJob)
{
    Point<OS::Unit> q0(p0);
    Point<OS::Unit> q1(p1);
    plot_nostart(q1, q0);
    plot_noend(q0, q1);
    return plot_dottedbothends(q0, q1, p2, coreJob);
}

MyError plot_dotted(const Point<OS::Unit>& p0,
                    const Point<OS::Unit>& p1,
                    const Point<OS::Unit>& p2,
                    CoreJobWS& coreJob)
{
    return plot_dottedbothends(p0, p1, p2, coreJob);
}
#endif

MyError plot_fillclipbox(CoreJobWS& coreJob)
{
    if ((coreJob.disabled & Disabled_NullClip) != 0u)
        return nullptr;

    return vdu_counted_string(plot_clgstring);
}
