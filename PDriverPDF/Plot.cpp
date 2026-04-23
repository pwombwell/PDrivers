#include "Core/PDriver.h"
#include "Plot.h"

#include "PlotDraw.h"

#include "Colour.h"
#include "JobWS.h"
#include "Output.h"
#include "PDriverPDF.h"
#include "Private.h"

#include "Core/Job.h"
#include "Core/OS.h"

#include <stdint.h>

static MyError plotPrepareOutput(Output& output,
                                 JobWS& job)
{
#if PSCoordSpeedUps
    MyError err = ensure_OScoords(output, job);
    if (err != nullptr)
        return err;

    return colour_ensure(job);
#else
    (void)output;
    (void)job;
    return nullptr;
#endif
}

static MyError pdf_stroke(Output& output)
{
    return output.write("S\n");
}

static MyError pdf_fill(Output& output)
{
    return output.write("f\n");
}

static MyError pdf_fillAndStroke(Output& output)
{
    return output.write("B\n");
}

static MyError pdf_rect(const Rect<OS::Unit>& rect,
                        Output& output)
{
    return output.writeRect(rect);
}

MyError plot_draw_start(PlotDrawMode mode,
                        CoreJobWS& coreJob)
{
    (void)mode;
    JobWS& job = toJobWS(coreJob);
    Output output(job);
    return plotPrepareOutput(output, job);
}

MyError plot_draw_move(const Draw::Point& point,
                       CoreJobWS& coreJob)
{
    Output output(toJobWS(coreJob));
    return output.moveTo(point);
}

MyError plot_draw_line(const Draw::Point& point,
                       CoreJobWS& coreJob)
{
    Output output(toJobWS(coreJob));
    return output.lineTo(point);
}

MyError plot_draw_bezier(const Draw::Point& control1,
                         const Draw::Point& control2,
                         const Draw::Point& endPoint,
                         CoreJobWS& coreJob)
{
    Output output(toJobWS(coreJob));
    return output.bezierTo(control1, control2, endPoint);
}

MyError plot_draw_close(CoreJobWS& coreJob)
{
    Output output(toJobWS(coreJob));
    return output.closePath();
}

MyError plot_draw_finish(PlotDrawMode mode,
                         CoreJobWS& coreJob)
{
    Output output(toJobWS(coreJob));

    switch (mode) {
    case PlotDrawMode_Stroke:
        return pdf_stroke(output);
    case PlotDrawMode_FillStroke:
        return pdf_fillAndStroke(output);
    case PlotDrawMode_FillOnly:
        return pdf_fill(output);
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

#if defined(RealDottedLines) && RealDottedLines
static MyError plotGenerateDotDash(Draw::Unit* dashValues,
                                   uint32_t& dashCount)
{
    uint32_t r0 = 163;
    uint32_t r1 = 242;
    uint32_t r2 = 65;
    MyError err = XOS_Byte(&r0, &r1, &r2);
    if (err != nullptr)
        return err;

    uint32_t length = r2 & 0x3f;
    if (length == 0)
        length = 64;

    union {
        uint32_t w[3];
        uint8_t  b[12];
    } buffer;
    buffer.b[3] = 6;
    if ((err = XOS_Word(10, &buffer.b[3])) != nullptr)
        return err;

    uint64_t bits = ((uint64_t)buffer.w[2] << 32) | buffer.w[1];
    const Draw::Unit elementLength = Draw::Unit::fromInt(2);

    dashCount = 0;
    Draw::Unit accum = Draw::Unit::zero();
    int state = 1; // dot

    for (uint32_t i = 0; i < length; ++i) {
        const int bit = (bits >> 63) & 1;
        bits <<= 1;
        if (bit == state) {
            accum += elementLength;
        } else {
            dashValues[dashCount++] = accum;
            accum = elementLength;
            state ^= 1;
        }
    }

    dashValues[dashCount++] = accum;
    if ((dashCount & 1) != 0)
        dashValues[dashCount++] = Draw::Unit::zero();

    return nullptr;
}

static MyError plotOutputDashPattern(const Draw::Unit* dashValues,
                                     uint32_t dashCount,
                                     Output& output)
{
    MyError err = output.write("[ ");
    if (err != nullptr)
        return err;

    for (uint32_t i = 0; i < dashCount; ++i) {
        if ((err = output.writeCoordSpace(dashValues[i])) != nullptr)
            return err;
    }

    return output.write("] 0 d\n");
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

MyError plot_dottedbothends(const Point<OS::Unit>& p0,
                            const Point<OS::Unit>& p1,
                            const Point<OS::Unit>& p2,
                            CoreJobWS& coreJob)
{
    (void)p2;
    JobWS& job = toJobWS(coreJob);
    Output output(job);

    MyError err = plot_draw_start(PlotDrawMode_Stroke, coreJob);
    if (err != nullptr)
        return err;

    Draw::Unit dashValues[66];
    uint32_t dashCount = 0;
    if ((err = plotGenerateDotDash(dashValues, dashCount)) != nullptr)
        return err;

    if ((err = output.write("q\n")) != nullptr)
        return err;
    if ((err = plotOutputDashPattern(dashValues, dashCount, output)) != nullptr)
        return err;
    if ((err = plot_dotted_path(p0, p1, coreJob)) != nullptr)
        return err;
    if ((err = plot_draw_finish(PlotDrawMode_Stroke, coreJob)) != nullptr)
        return err;

    return output.write("Q\n");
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
    const Rect<OS::Unit>& graphicsWindow = coreJob.graphicswindow;
    if (graphicsWindow.isEmpty())
        return nullptr;

    JobWS& job = toJobWS(coreJob);
    Output output(job);

    MyError err = plotPrepareOutput(output, job);
    if (err != nullptr)
        return err;
    if ((err = pdf_rect(graphicsWindow, output)) != nullptr)
        return err;

    return pdf_fill(output);
}
