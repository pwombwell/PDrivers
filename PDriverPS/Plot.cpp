#include "Core/PDriver.h"
#include "Plot.h"

#include "PlotDraw.h"

#include "Colour.h"
#include "JobWS.h"
#include "Output.h"
#include "PDriverPS.h"
#include "Private.h"

#include "Core/Job.h"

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

static MyError ps_stroke(Output& output)
{
    return output.write("stroke\n");
}

static MyError ps_fill(Output& output)
{
    return output.write("fill\n");
}

static MyError ps_fillAndStroke(Output& output,
                                JobWS& job)
{
    MyError err = output_gsave(output, job);
    if (err != nullptr)
        return err;
    if ((err = ps_fill(output)) != nullptr)
        return err;
    if ((err = output_grestore(output, job)) != nullptr)
        return err;

    return ps_stroke(output);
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
    JobWS& job = toJobWS(coreJob);
    Output output(job);

    switch (mode) {
    case PlotDrawMode_Stroke:
        return ps_stroke(output);
    case PlotDrawMode_FillStroke:
        return ps_fillAndStroke(output, job);
    case PlotDrawMode_FillOnly:
        return ps_fill(output);
    }

    return nullptr;
}

#if defined(RealDottedLines) && RealDottedLines
MyError plot_dottedbothends(const Point<OS::Unit>& p0,
                            const Point<OS::Unit>& p1,
                            const Point<OS::Unit>& p2,
                            CoreJobWS& coreJob)
{
    (void)p0;
    (void)p1;
    (void)p2;
    (void)coreJob;
    return nullptr;
}

MyError plot_dottedstartonly(const Point<OS::Unit>& p0,
                             const Point<OS::Unit>& p1,
                             const Point<OS::Unit>& p2,
                             CoreJobWS& coreJob)
{
    return plot_dottedbothends(p0, p1, p2, coreJob);
}

MyError plot_dottedendonly(const Point<OS::Unit>& p0,
                           const Point<OS::Unit>& p1,
                           const Point<OS::Unit>& p2,
                           CoreJobWS& coreJob)
{
    return plot_dottedbothends(p0, p1, p2, coreJob);
}

MyError plot_dottednoends(const Point<OS::Unit>& p0,
                          const Point<OS::Unit>& p1,
                          const Point<OS::Unit>& p2,
                          CoreJobWS& coreJob)
{
    return plot_dottedbothends(p0, p1, p2, coreJob);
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
    JobWS& job = toJobWS(coreJob);
    Output output(job);

#if PSCoordSpeedUps
    MyError err;
    if ((err = colour_ensure(job)) != nullptr)
        return err;
#endif

    return output.write("CP fill\n");
}
