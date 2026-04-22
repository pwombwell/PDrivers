#include "Core/PDriver.h"
#include "Plot.h"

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

static MyError pdf_moveto(const Point<OS::Unit>& point,
                          Output& output)
{
    MyError err = output.writeCoordPair(point);
    if (err != nullptr)
        return err;

    return output.write("m\n");
}

static MyError pdf_moveto(const Draw::Point& point,
                          Output& output)
{
    MyError err = output.writeCoordPair(point);
    if (err != nullptr)
        return err;

    return output.write("m\n");
}

static MyError pdf_lineto(const Point<OS::Unit>& point,
                          Output& output)
{
    MyError err = output.writeCoordPair(point);
    if (err != nullptr)
        return err;

    return output.write("l\n");
}

static MyError pdf_curveto(const Draw::Point& control1,
                           const Draw::Point& control2,
                           const Draw::Point& endPoint,
                           Output& output)
{
    MyError err = output.writeCoordPair(control1);
    if (err != nullptr)
        return err;
    if ((err = output.writeCoordPair(control2)) != nullptr)
        return err;
    if ((err = output.writeCoordPair(endPoint)) != nullptr)
        return err;

    return output.write("c\n");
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

static MyError pdf_fillAndStroke(Output& output)
{
    return output.write("B\n");
}

static MyError pdf_rect(const Rect<OS::Unit>& rect,
                        Output& output)
{
    return output.writeRect(rect);
}

static Draw::Unit plotTimesK(Draw::Unit value)
{
    // 4*(sqrt(2)-1)/3 = &8D6289/2^24
    int32_t tmp = value.raw() * 0x8d;
    int32_t accum = tmp >> 8;
    tmp = value.raw() * 0x62;
    accum += tmp >> 16;
    tmp = value.raw() * 0x89;
    accum += tmp >> 24;

    return Draw::Unit::fromRaw(accum);
}

static Draw::Unit plotDivide(const Base::BigFixed<16>& numerator,
                             const Draw::Unit& denominator)
{
    return Draw::Unit::fromRaw((int32_t)(numerator.raw() / denominator.raw()));
}

static Base::Fixed<16> divideAndScale(const OS::BigUnit& numerator,
                                      const OS::BigUnit& divisor)
{
    int64_t d = divisor.value < 0 ? -divisor.value : divisor.value;
    if (d == 0)
        return Base::Fixed<16>::zero();

    int32_t sign = (numerator.value < 0) ? -1 : 1;
    int64_t scaled = ((numerator.value < 0) ? -numerator.value : numerator.value) << 16;
    int64_t q = (scaled + (d >> 1)) / d;
    if (sign < 0)
        q = -q;

    return Base::Fixed<16>::fromRaw((int32_t)q);
}

static Draw::Unit scaleAndSqrt(const OS::BigUnit& value)
{
    return Draw::Unit::fromRaw((value << 16).sqrt().raw());
}

static Draw::Point addDrawPoints(const Draw::Point& a,
                                 const Draw::Point& b)
{
    return Draw::Point(a.x + b.x, a.y + b.y);
}

static void plotGetRadiusAndBezierFactor(const OS::BigUnit& radiusSq,
                                         Draw::Unit& radiusOut,
                                         Draw::Unit& kOut)
{
    radiusOut = scaleAndSqrt(radiusSq);
    kOut = plotTimesK(radiusOut);
}

static MyError plotOutputCirclePath(const Point<OS::Unit>& edge,
                                    const Point<OS::Unit>& centre,
                                    Output& output)
{
    const Offset<OS::Unit> diff(centre - edge);
    const OS::BigUnit radiusSq(diff.dx.mul64(diff.dx) +
                               diff.dy.mul64(diff.dy));

    Draw::Unit radius;
    Draw::Unit k;
    plotGetRadiusAndBezierFactor(radiusSq, radius, k);

    if (radius == Draw::Unit::zero())
        return pdf_moveto(centre, output);

    const Draw::Point centrePoint(Draw::fromOSUnit(centre));
    const Draw::Unit xRight = centrePoint.x + radius;
    const Draw::Unit xLeft = centrePoint.x - radius;
    const Draw::Unit yTop = centrePoint.y + radius;
    const Draw::Unit yBottom = centrePoint.y - radius;

    MyError err = pdf_moveto(Draw::Point(centrePoint.x, yBottom), output);
    if (err != nullptr)
        return err;
    if ((err = pdf_curveto(Draw::Point(centrePoint.x + k, yBottom),
                           Draw::Point(xRight, centrePoint.y - k),
                           Draw::Point(xRight, centrePoint.y),
                           output)) != nullptr)
        return err;
    if ((err = pdf_curveto(Draw::Point(xRight, centrePoint.y + k),
                           Draw::Point(centrePoint.x + k, yTop),
                           Draw::Point(centrePoint.x, yTop),
                           output)) != nullptr)
        return err;
    if ((err = pdf_curveto(Draw::Point(centrePoint.x - k, yTop),
                           Draw::Point(xLeft, centrePoint.y + k),
                           Draw::Point(xLeft, centrePoint.y),
                           output)) != nullptr)
        return err;

    return pdf_curveto(Draw::Point(xLeft, centrePoint.y - k),
                       Draw::Point(centrePoint.x - k, yBottom),
                       Draw::Point(centrePoint.x, yBottom),
                       output);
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
#endif

enum Quadrant { Q0, Q1, Q2, Q3 };

static Quadrant quadrant(const Draw::Point& point)
{
    if (point.x < Draw::Unit::zero())
        return (point.y > Draw::Unit::zero()) ? Q1 : Q2;
    if (point.y < Draw::Unit::zero())
        return Q3;
    if (point.x == Draw::Unit::zero())
        return Q1;

    return Q0;
}

static Draw::Point boundaryForQuadrant(Quadrant quadrant,
                                       const Draw::Unit& radius)
{
    const Draw::Unit zero = Draw::Unit::zero();

    switch (quadrant) {
    case Q0:
        return Draw::Point(zero, radius);
    case Q1:
        return Draw::Point(-radius, zero);
    case Q2:
        return Draw::Point(zero, -radius);
    case Q3:
        return Draw::Point(radius, zero);
    }

    return Draw::Point();
}

static bool needsBoundaryBefore(const Draw::Point& a,
                                const Draw::Point& b)
{
    const Draw::Unit zero = Draw::Unit::zero();

    if (b.x >= zero) {
        if (b.x == zero && a.x == zero)
            return false;
        if (a.y > b.y)
            return true;
    } else {
        if (a.y < b.y)
            return true;
        if (a.y == zero)
            return false;
    }

    if (b.y >= zero)
        return a.x < b.x;

    return a.x > b.x;
}

static void quarterControls(const Draw::Point& a,
                            const Draw::Unit& radius,
                            const Draw::Unit& k,
                            Draw::Point& control1,
                            Draw::Point& control2)
{
    const Draw::Unit zero = Draw::Unit::zero();

    if (a.x != zero) {
        if (a.x > zero) {
            control1 = Draw::Point(radius, k);
            control2 = Draw::Point(k, radius);
        } else {
            control1 = Draw::Point(-radius, -k);
            control2 = Draw::Point(-k, -radius);
        }
        return;
    }

    if (a.y > zero) {
        control1 = Draw::Point(-k, radius);
        control2 = Draw::Point(-radius, k);
    } else {
        control1 = Draw::Point(k, -radius);
        control2 = Draw::Point(radius, -k);
    }
}

static MyError plotOutputArcPath(const Point<OS::Unit>& end,
                                 const Point<OS::Unit>& start,
                                 const Point<OS::Unit>& centre,
                                 Output& output)
{
    const Draw::Unit zero = Draw::Unit::zero();

    const Offset<OS::Unit> centreOffset(centre.toOffset());
    const Point<OS::Unit> endRel = end - centreOffset;
    const Point<OS::Unit> startRel = start - centreOffset;

    const OS::BigUnit angleSq(endRel.x.mul64(endRel.x) +
                              endRel.y.mul64(endRel.y));
    const OS::BigUnit radiusSq(startRel.x.mul64(startRel.x) +
                               startRel.y.mul64(startRel.y));

    const Draw::Unit angleLen = scaleAndSqrt(angleSq);
    const Draw::Unit radius = scaleAndSqrt(radiusSq);
    if (radius == zero)
        return pdf_moveto(start, output);

    const Draw::Unit kQuarter = plotTimesK(radius);

    const Draw::Point centrePoint(Draw::fromOSUnit(centre));
    Draw::Point pointA(Draw::fromOSUnit(startRel));
    Draw::Point pointB(Draw::fromOSUnit(endRel));

    if (angleLen == zero) {
        pointB = pointA;
    } else {
        pointB = Draw::Point(plotDivide(pointB.x.mul64(radius), angleLen),
                             plotDivide(pointB.y.mul64(radius), angleLen));

        if (pointB.y == zero)
            pointB.x = radius;
        if (pointB.x == zero)
            pointB.y = radius;
    }

    MyError err = pdf_moveto(addDrawPoints(centrePoint, pointA), output);
    if (err != nullptr)
        return err;

    for (;;) {
        Draw::Point segment(pointB);

        const Quadrant quadA = quadrant(pointA);
        const Quadrant quadB = quadrant(pointB);

        if (quadA != quadB || needsBoundaryBefore(pointA, segment))
            segment = boundaryForQuadrant(quadA, radius);

        if (pointA.x == zero || pointA.y == zero) {
            Draw::Point control1;
            Draw::Point control2;
            quarterControls(pointA, radius, kQuarter, control1, control2);

            err = pdf_curveto(addDrawPoints(centrePoint, control1),
                              addDrawPoints(centrePoint, control2),
                              addDrawPoints(centrePoint, segment),
                              output);
        } else {
            const Point<OS::Unit> a(pointA.x.toIntTruncated(),
                                    pointA.y.toIntTruncated());
            const Point<OS::Unit> b(segment.x.toIntTruncated(),
                                    segment.y.toIntTruncated());

            const OS::BigUnit r9(radiusSq +
                                 a.x.mul64(b.x) +
                                 a.y.mul64(b.y));
            const OS::BigUnit doubled(r9.mul(radiusSq) * 2);
            const OS::BigUnit numerator((doubled.sqrt() - r9) * 4);
            OS::BigUnit divisor((a.x.mul64(b.y) - a.y.mul64(b.x)) * 3);

            if (divisor == OS::Unit(0))
                break;
            if (divisor < OS::Unit(0))
                divisor = -divisor;

            Base::Fixed<16> k = divideAndScale(numerator, divisor);
            if (k.raw() < 0)
                k = -k;

            const Draw::Point control1(pointA.x - pointA.y.mul(k),
                                       pointA.y + pointA.x.mul(k));
            const Draw::Point control2(segment.x + segment.y.mul(k),
                                       segment.y - segment.x.mul(k));

            err = pdf_curveto(addDrawPoints(centrePoint, control1),
                              addDrawPoints(centrePoint, control2),
                              addDrawPoints(centrePoint, segment),
                              output);
        }

        if (err != nullptr)
            return err;

        pointA = segment;
        if (pointA == pointB)
            break;
    }

    return nullptr;
}

static MyError plotOutputEllipsePath(const Point<OS::Unit>& p0,
                                     const Point<OS::Unit>& p1,
                                     const Point<OS::Unit>& centre,
                                     Output& output)
{
    const Draw::Point s0(Draw::fromOSUnit(p0));
    const Draw::Point s1(Draw::fromOSUnit(p1));
    const Draw::Point centrePoint(Draw::fromOSUnit(centre));

    const Draw::Unit z = s0.x - centrePoint.x;
    const Draw::Unit y = s0.y - centrePoint.y;
    const Draw::Unit x = s1.x - centrePoint.x;
    const Draw::Unit ky = plotTimesK(y);
    const Draw::Unit kx = plotTimesK(x);
    const Draw::Unit kz = plotTimesK(z);

    MyError err = pdf_moveto(Draw::Point(centrePoint.x + x, centrePoint.y), output);
    if (err != nullptr)
        return err;
    if ((err = pdf_curveto(Draw::Point(centrePoint.x + x + kz, centrePoint.y + ky),
                           Draw::Point(centrePoint.x + z + kx, centrePoint.y + y),
                           Draw::Point(centrePoint.x + z, centrePoint.y + y),
                           output)) != nullptr)
        return err;
    if ((err = pdf_curveto(Draw::Point(centrePoint.x + z - kx, centrePoint.y + y),
                           Draw::Point(centrePoint.x - x + kz, centrePoint.y + ky),
                           Draw::Point(centrePoint.x - x, centrePoint.y),
                           output)) != nullptr)
        return err;
    if ((err = pdf_curveto(Draw::Point(centrePoint.x - x - kz, centrePoint.y - ky),
                           Draw::Point(centrePoint.x - z - kx, centrePoint.y - y),
                           Draw::Point(centrePoint.x - z, centrePoint.y - y),
                           output)) != nullptr)
        return err;

    return pdf_curveto(Draw::Point(centrePoint.x - z + kx, centrePoint.y - y),
                       Draw::Point(centrePoint.x + x - kz, centrePoint.y - ky),
                       Draw::Point(centrePoint.x + x, centrePoint.y),
                       output);
}

static MyError plotLineCommon(const Point<OS::Unit>& p0,
                              const Point<OS::Unit>& p1,
                              CoreJobWS& coreJob)
{
    JobWS& job = toJobWS(coreJob);
    Output output(job);

    MyError err = plotPrepareOutput(output, job);
    if (err != nullptr)
        return err;
    if ((err = pdf_moveto(p1, output)) != nullptr)
        return err;
    if ((err = pdf_lineto(p0, output)) != nullptr)
        return err;

    return pdf_stroke(output);
}

MyError plot_linebothends(const Point<OS::Unit>& p0,
                          const Point<OS::Unit>& p1,
                          const Point<OS::Unit>& p2,
                          CoreJobWS& coreJob)
{
    (void)p2;
    return plotLineCommon(p0, p1, coreJob);
}

MyError plot_linestartonly(const Point<OS::Unit>& p0,
                           const Point<OS::Unit>& p1,
                           const Point<OS::Unit>& p2,
                           CoreJobWS& coreJob)
{
    (void)p2;
    Point<OS::Unit> q0(p0);
    plot_noend(q0, p1);
    return plotLineCommon(q0, p1, coreJob);
}

MyError plot_lineendonly(const Point<OS::Unit>& p0,
                         const Point<OS::Unit>& p1,
                         const Point<OS::Unit>& p2,
                         CoreJobWS& coreJob)
{
    (void)p2;
    Point<OS::Unit> q1(p1);
    plot_nostart(q1, p0);
    return plotLineCommon(p0, q1, coreJob);
}

MyError plot_linenoends(const Point<OS::Unit>& p0,
                        const Point<OS::Unit>& p1,
                        const Point<OS::Unit>& p2,
                        CoreJobWS& coreJob)
{
    (void)p2;
    Point<OS::Unit> q0(p0);
    Point<OS::Unit> q1(p1);
    plot_nostart(q1, q0);
    plot_noend(q0, q1);
    return plotLineCommon(q0, q1, coreJob);
}

MyError plot_line(const Point<OS::Unit>& p0,
                  const Point<OS::Unit>& p1,
                  const Point<OS::Unit>& p2,
                  CoreJobWS& coreJob)
{
    return plot_linebothends(p0, p1, p2, coreJob);
}

#if defined(RealDottedLines) && RealDottedLines
MyError plot_dottedbothends(const Point<OS::Unit>& p0,
                            const Point<OS::Unit>& p1,
                            const Point<OS::Unit>& p2,
                            CoreJobWS& coreJob)
{
    (void)p2;
    JobWS& job = toJobWS(coreJob);
    Output output(job);

    MyError err = plotPrepareOutput(output, job);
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
    if ((err = pdf_moveto(p1, output)) != nullptr)
        return err;
    if ((err = pdf_lineto(p0, output)) != nullptr)
        return err;
    if ((err = pdf_stroke(output)) != nullptr)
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

MyError plot_strokecircle(const Point<OS::Unit>& p0,
                          const Point<OS::Unit>& p1,
                          const Point<OS::Unit>& p2,
                          CoreJobWS& coreJob)
{
    (void)p2;
    JobWS& job = toJobWS(coreJob);
    Output output(job);

    MyError err = plotPrepareOutput(output, job);
    if (err != nullptr)
        return err;
    if ((err = plotOutputCirclePath(p0, p1, output)) != nullptr)
        return err;
    if ((err = pdf_closepath(output)) != nullptr)
        return err;

    return pdf_stroke(output);
}

MyError plot_fillcircle(const Point<OS::Unit>& p0,
                        const Point<OS::Unit>& p1,
                        const Point<OS::Unit>& p2,
                        CoreJobWS& coreJob)
{
    (void)p2;
    JobWS& job = toJobWS(coreJob);
    Output output(job);

    MyError err = plotPrepareOutput(output, job);
    if (err != nullptr)
        return err;
    if ((err = plotOutputCirclePath(p0, p1, output)) != nullptr)
        return err;
    if ((err = pdf_closepath(output)) != nullptr)
        return err;

    return pdf_fillAndStroke(output);
}

MyError plot_strokearc(const Point<OS::Unit>& p0,
                       const Point<OS::Unit>& p1,
                       const Point<OS::Unit>& p2,
                       CoreJobWS& coreJob)
{
    JobWS& job = toJobWS(coreJob);
    Output output(job);

    MyError err = plotPrepareOutput(output, job);
    if (err != nullptr)
        return err;
    if ((err = plotOutputArcPath(p0, p1, p2, output)) != nullptr)
        return err;

    return pdf_stroke(output);
}

MyError plot_fillchord(const Point<OS::Unit>& p0,
                       const Point<OS::Unit>& p1,
                       const Point<OS::Unit>& p2,
                       CoreJobWS& coreJob)
{
    JobWS& job = toJobWS(coreJob);
    Output output(job);

    MyError err = plotPrepareOutput(output, job);
    if (err != nullptr)
        return err;
    if ((err = plotOutputArcPath(p0, p1, p2, output)) != nullptr)
        return err;
    if ((err = pdf_closepath(output)) != nullptr)
        return err;

    return pdf_fillAndStroke(output);
}

MyError plot_fillsector(const Point<OS::Unit>& p0,
                        const Point<OS::Unit>& p1,
                        const Point<OS::Unit>& p2,
                        CoreJobWS& coreJob)
{
    JobWS& job = toJobWS(coreJob);
    Output output(job);

    MyError err = plotPrepareOutput(output, job);
    if (err != nullptr)
        return err;
    if ((err = plotOutputArcPath(p0, p1, p2, output)) != nullptr)
        return err;
    if ((err = pdf_lineto(p2, output)) != nullptr)
        return err;
    if ((err = pdf_closepath(output)) != nullptr)
        return err;

    return pdf_fillAndStroke(output);
}

MyError plot_strokeellipse(const Point<OS::Unit>& p0,
                           const Point<OS::Unit>& p1,
                           const Point<OS::Unit>& p2,
                           CoreJobWS& coreJob)
{
    JobWS& job = toJobWS(coreJob);
    Output output(job);

    MyError err = plotPrepareOutput(output, job);
    if (err != nullptr)
        return err;
    if ((err = plotOutputEllipsePath(p0, p1, p2, output)) != nullptr)
        return err;
    if ((err = pdf_closepath(output)) != nullptr)
        return err;

    return pdf_stroke(output);
}

MyError plot_fillellipse(const Point<OS::Unit>& p0,
                         const Point<OS::Unit>& p1,
                         const Point<OS::Unit>& p2,
                         CoreJobWS& coreJob)
{
    JobWS& job = toJobWS(coreJob);
    Output output(job);

    MyError err = plotPrepareOutput(output, job);
    if (err != nullptr)
        return err;
    if ((err = plotOutputEllipsePath(p0, p1, p2, output)) != nullptr)
        return err;
    if ((err = pdf_closepath(output)) != nullptr)
        return err;

    return pdf_fillAndStroke(output);
}

MyError plot_parallelogram(const Point<OS::Unit>& p0,
                           const Point<OS::Unit>& p1,
                           const Point<OS::Unit>& p2,
                           CoreJobWS& coreJob)
{
    JobWS& job = toJobWS(coreJob);
    Output output(job);
    const Point<OS::Unit> p3(p2.x + p0.x - p1.x,
                             p2.y + p0.y - p1.y);

    MyError err = plotPrepareOutput(output, job);
    if (err != nullptr)
        return err;
    if ((err = pdf_moveto(p2, output)) != nullptr)
        return err;
    if ((err = pdf_lineto(p1, output)) != nullptr)
        return err;
    if ((err = pdf_lineto(p0, output)) != nullptr)
        return err;
    if ((err = pdf_lineto(p3, output)) != nullptr)
        return err;
    if ((err = pdf_closepath(output)) != nullptr)
        return err;

    return pdf_fillAndStroke(output);
}

MyError plot_rectangle(const Point<OS::Unit>& p0,
                       const Point<OS::Unit>& p1,
                       const Point<OS::Unit>& p2,
                       CoreJobWS& coreJob)
{
    (void)p2;
    JobWS& job = toJobWS(coreJob);
    Output output(job);

    MyError err = plotPrepareOutput(output, job);
    if (err != nullptr)
        return err;
    if ((err = pdf_moveto(p1, output)) != nullptr)
        return err;
    if ((err = pdf_lineto(Point<OS::Unit>(p0.x, p1.y), output)) != nullptr)
        return err;
    if ((err = pdf_lineto(p0, output)) != nullptr)
        return err;
    if ((err = pdf_lineto(Point<OS::Unit>(p1.x, p0.y), output)) != nullptr)
        return err;
    if ((err = pdf_closepath(output)) != nullptr)
        return err;

    return pdf_fillAndStroke(output);
}

MyError plot_triangle(const Point<OS::Unit>& p0,
                      const Point<OS::Unit>& p1,
                      const Point<OS::Unit>& p2,
                      CoreJobWS& coreJob)
{
    JobWS& job = toJobWS(coreJob);
    Output output(job);

    MyError err = plotPrepareOutput(output, job);
    if (err != nullptr)
        return err;
    if ((err = pdf_moveto(p2, output)) != nullptr)
        return err;
    if ((err = pdf_lineto(p1, output)) != nullptr)
        return err;
    if ((err = pdf_lineto(p0, output)) != nullptr)
        return err;
    if ((err = pdf_closepath(output)) != nullptr)
        return err;

    return pdf_fillAndStroke(output);
}

MyError plot_point(const Point<OS::Unit>& p0,
                   const Point<OS::Unit>& p1,
                   const Point<OS::Unit>& p2,
                   CoreJobWS& coreJob)
{
    (void)p1;
    Point<OS::Unit> bottomLeft(p0);
    bottomLeft -= Offset<OS::Unit>(OS::Unit(1), OS::Unit(1));
    Rect<OS::Unit> pixel(bottomLeft,
                         Size<OS::Unit>(OS::Unit(2), OS::Unit(2)));
    return plot_rectangle(Point<OS::Unit>(pixel.x1, pixel.y1),
                          Point<OS::Unit>(pixel.x0, pixel.y0),
                          p2,
                          coreJob);
}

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
