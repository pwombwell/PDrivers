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

static inline Draw::Path plot_path(JobWS& job)
{
    return job.plot().path();
}

static inline Draw::PathComponent* plot_path_components(JobWS& job)
{
    return plot_path(job).components();
}

static Draw::Matrix plot_builddrawmatrix(JobWS& job)
{
    Draw::Matrix matrix = Draw::Matrix::identity();
    matrix.translate(Draw::fromOSUnit(job.usersoffset));
    return matrix;
}

static MyError plot_strokeit(Draw::Path path,
                             JobWS& job,
                             CoreWS& ws)
{
    (void)ws;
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

static MyError plot_fillit(Draw::Path path,
                           JobWS& job,
                           CoreWS& ws)
{
    uint32_t flags = 0;
#if PrinterDrawBit
    flags |= (1u << 16);
#endif

    const Draw::Matrix matrix = plot_builddrawmatrix(job);
    MyError err = XDraw_Fill(path, flags, &matrix, Draw::Unit::zero());
    if (err != nullptr)
        return err;

    return plot_strokeit(path, job, ws);
}

// `plot_timesK`
// we now need to calculate radius * 4*(sqrt(2) -1)/3
// to obtain the appropriate control points for 90 degree Beziers
// with ends horizontally/vertically aligned with the centre
static Draw::Unit plot_timesK(Draw::Unit value)
{
    // 4*(sqrt(2)-1)/3 = &8D6289/2^24
    int32_t tmp = value.raw() * 0x8D;
    int32_t accum = tmp >> 8;
    tmp = value.raw() * 0x62;
    accum += (tmp >> 16);
    tmp = value.raw() * 0x89;
    accum += tmp >> 24;

    return Draw::Unit::fromRaw(accum);
}

static Draw::Unit plot_divide(const Base::BigFixed<16>& numerator,
                              const Draw::Unit& denominator)
{
    return Draw::Unit::fromRaw((int32_t)(numerator.raw() / denominator.raw()));
}

static void get_radius_and_bezier_factor(uint32_t radiusSq,
                                         Draw::Unit& radiusOut,
                                         Draw::Unit& kOut)
{
    radiusOut = Draw::Unit::fromRaw((int32_t)SquareRoot(radiusSq));
    kOut = plot_timesK(radiusOut);
}

static Draw::Path plot_generate_line_path(JobWS& job,
                                          const Point<OS::Unit>& p0,
                                          const Point<OS::Unit>& p1)
{
    Draw::Path pathObject = plot_path(job);
    Draw::PathComponent* path = pathObject.components();
    Draw::Point s0(Draw::fromOSUnit(p0));
    Draw::Point s1(Draw::fromOSUnit(p1));

    path[0] = Draw::DrawOp_Move;
    path[1] = s1.x;
    path[2] = s1.y;
    path[3] = Draw::DrawOp_Line;
    path[4] = s0.x;
    path[5] = s0.y;
    path[6] = Draw::DrawOp_End;

    return pathObject;
}

static Draw::Path plot_generate_circle_path(JobWS& job,
                                            const Point<OS::Unit>& p0,
                                            const Point<OS::Unit>& p1)
{
    const int32_t dx = (p1.x - p0.x).raw();
    const int32_t dy = (p1.y - p0.y).raw();
    const uint32_t radiusSq = (uint32_t)((int64_t)dx * dx + (int64_t)dy * dy);

    Draw::Unit radius;
    Draw::Unit k;
    get_radius_and_bezier_factor(radiusSq, radius, k);

    Draw::Point centre(Draw::fromOSUnit(p1));
    Draw::Unit xRight = centre.x + radius;
    Draw::Unit xLeft = centre.x - radius;
    Draw::Unit yTop = centre.y + radius;
    Draw::Unit yBottom = centre.y - radius;

    Draw::Path pathObject = plot_path(job);
    Draw::PathComponent* path = pathObject.components();

    path[0] = Draw::DrawOp_Move;
    path[1] = centre.x;
    path[2] = yBottom;
    path[3] = Draw::DrawOp_Bezier;
    path[4] = centre.x + k;
    path[5] = yBottom;
    path[6] = xRight;
    path[7] = centre.y - k;
    path[8] = xRight;
    path[9] = centre.y;
    path[10] = Draw::DrawOp_Bezier;
    path[11] = xRight;
    path[12] = centre.y + k;
    path[13] = centre.x + k;
    path[14] = yTop;
    path[15] = centre.x;
    path[16] = yTop;
    path[17] = Draw::DrawOp_Bezier;
    path[18] = centre.x - k;
    path[19] = yTop;
    path[20] = xLeft;
    path[21] = centre.y + k;
    path[22] = xLeft;
    path[23] = centre.y;
    path[24] = Draw::DrawOp_Bezier;
    path[25] = xLeft;
    path[26] = centre.y - k;
    path[27] = centre.x - k;
    path[28] = yBottom;
    path[29] = centre.x;
    path[30] = yBottom;
    path[31] = Draw::DrawOp_End;

    return pathObject;
}

static Draw::Path plot_generate_ellipse_path(JobWS& job,
                                             const Point<OS::Unit>& p0,
                                             const Point<OS::Unit>& p1,
                                             const Point<OS::Unit>& p2)
{
    Draw::Point s0(Draw::fromOSUnit(p0));
    Draw::Point s1(Draw::fromOSUnit(p1));
    Draw::Point c(Draw::fromOSUnit(p2));

    Draw::Unit z = s0.x - c.x;
    Draw::Unit y = s0.y - c.y;
    Draw::Unit x = s1.x - c.x;
    Draw::Unit ky = plot_timesK(y);
    Draw::Unit kx = plot_timesK(x);
    Draw::Unit kz = plot_timesK(z);

    Draw::Path pathObject = plot_path(job);
    Draw::PathComponent* path = pathObject.components();

    path[0] = Draw::DrawOp_Move;
    path[1] = c.x + x;
    path[2] = c.y;
    path[3] = Draw::DrawOp_Bezier;
    path[4] = c.x + x + kz;
    path[5] = c.y + ky;
    path[6] = c.x + z + kx;
    path[7] = c.y + y;
    path[8] = c.x + z;
    path[9] = c.y + y;
    path[10] = Draw::DrawOp_Bezier;
    path[11] = c.x + z - kx;
    path[12] = c.y + y;
    path[13] = c.x - x + kz;
    path[14] = c.y + ky;
    path[15] = c.x - x;
    path[16] = c.y;
    path[17] = Draw::DrawOp_Bezier;
    path[18] = c.x - x - kz;
    path[19] = c.y - ky;
    path[20] = c.x - z - kx;
    path[21] = c.y - y;
    path[22] = c.x - z;
    path[23] = c.y - y;
    path[24] = Draw::DrawOp_Bezier;
    path[25] = c.x - z + kx;
    path[26] = c.y - y;
    path[27] = c.x + x - kz;
    path[28] = c.y - ky;
    path[29] = c.x + x;
    path[30] = c.y;
    path[31] = Draw::DrawOp_End;

    return pathObject;
}

static void plot_noend(Point<OS::Unit>& p0, const Point<OS::Unit>& p1)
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

static void plot_nostart(Point<OS::Unit>& p1, const Point<OS::Unit>& p0)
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
static MyError plot_generate_dot_dash(JobWS& job, CoreWS& ws)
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
    Draw::Unit* element[DashEntries] = job.plot().dashPatternElements();
    job.plot().setDashStyle(pattern);

    // read character defn 6 (dot dash patttern)
    // Rather than use a 9-byte buffer, use a 3-word buffer and ignore the
    // first three bytes. This aligns the reads, and avoids over-reading,
    // which the original ARM code does (harmlessly, as it reuses a buffer).
    union {
        uint32_t w[3];
        uint8_t  b[3*4];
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
            element[count++] = accum;
            accum = Draw::Unit(2);
            state ^= 1;
        }
    }

    element[count++] = accum;

    pattern->m_startOffset = Draw::Unit(0); // always start at the beginning(!)
    if ((count & 1) != 0)       // even pattern length?
        pattern[count++] = Draw::Unit(0);   // force realignment

    pattern->m_elementCount = count;

    return nullptr;
}
#endif

enum Quadrant { Q0, Q1, Q2, Q3};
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

static Draw::Point boundaryForQuadrant(Quadrant quad, const Draw::Unit& radius)
{
    const Draw::Unit zero = Draw::Unit::zero();

    switch (quad) {
        case Q0: return Draw::Point(zero, radius);
        case Q1: return Draw::Point(-radius, zero);
        case Q2: return Draw::Point(zero, -radius);
        case Q3: return Draw::Point(radius, zero);
    }

    return Draw::Point();
}

// Given two points A and B on the same circle, determine whether the
// anticlockwise arc from A to B crosses the next quadrant boundary
// before reaching B.
//
// returns true if the arc from A to B reaches the next quadrant boundary
// before it reaches B.
// true: you must first go to the axis boundary for A's quadrant. `07`
// false: you can go straight from A to B. `06`
static bool needsBoundaryBefore(const Draw::Point& a,
                                const Draw::Point& b)
{
    const Draw::Unit zero = Draw::Unit::zero();

    // `04`
    if (b.x >= zero) {
        // b is in Q0 or Q3, or on the y-axis
        if (b.x == zero && a.x == zero) return false;
        if (a.y > b.y) return true;         // need Ay < By
    } else {
        // `41`
        // b is in Q1 or Q2.
        if (a.y < b.y) return true;         // need Ay > By
        if (a.y == zero) return false;
    }

    // `42`
    if (b.y >= zero)
        return a.x < b.x;                   // need Ax > Bx

    // `43`
    return a.x > b.x;                       // need Ax < Bx
}

// `03`. Only entered if a.x == 0 || a.y == 0.
static void quarterControls(const Draw::Point& a,
                                  const Draw::Unit& radius,
                                  const Draw::Unit& k,
                                  Draw::Point& ctrl1,
                                  Draw::Point& ctrl2)
{
    const Draw::Unit zero = Draw::Unit::zero();

    if (a.x != zero) {
        // Ay == 0: control points determined by sign of Ax
        if (a.x > zero) {
            ctrl1 = Draw::Point(radius, k);
            ctrl2 = Draw::Point(k, radius);
        } else {
            ctrl1 = Draw::Point(-radius, -k);
            ctrl2 = Draw::Point(-k, -radius);
        }
        return;
    }

    // Ax == 0: control points determined by sign of Ay
    if (a.y > zero) {
        ctrl1 = Draw::Point(-k, radius);
        ctrl2 = Draw::Point(-radius, k);
    } else {
        ctrl1 = Draw::Point(k, -radius);
        ctrl2 = Draw::Point(radius, -k);
    }
}

static Draw::PathComponent* plot_generate_arc_path(JobWS& job,
                                                   const Point<OS::Unit>& end,
                                                   const Point<OS::Unit>& start,
                                                   const Point<OS::Unit>& c)
{
    const Draw::Unit zero = Draw::Unit::zero();

    // Adjust so 0,0 is centre.
    Offset<OS::Unit> centreOffset(c.toOffset());
    Point<OS::Unit> endRel = end - centreOffset;
    Point<OS::Unit> startRel = start - centreOffset;

    OS::BigUnit angleSq = endRel.x.mul64(endRel.x) + endRel.y.mul64(endRel.y);
    // Original keeps radiusSq in 32-bit value (though sqrt uses 64-bit temp).
    OS::BigUnit radiusSq = startRel.x.mul64(startRel.x) + startRel.y.mul64(startRel.y);

    Draw::Unit angleLen = scaleAndSqrt(angleSq);
    Draw::Unit radius = scaleAndSqrt(radiusSq);
    Draw::Unit kQuarter = plot_timesK(radius);

    const Draw::Point centre(Draw::fromOSUnit(c));
    Draw::Point pointA(Draw::fromOSUnit(startRel));
    Draw::Point pointB(Draw::fromOSUnit(endRel));

    if (angleLen == zero) { // avoid division by zero
        pointB = pointA;
    } else {
        // Re-scale angle vector so it lies on the edge of the circle.
        pointB = Draw::Point(plot_divide(pointB.x.mul64(radius), angleLen),
                             plot_divide(pointB.y.mul64(radius), angleLen));

        // set point so we hit it and terminate
        if (pointB.y == zero) pointB.x = radius;
        if (pointB.x == zero) pointB.y = radius;
    }

    // got start point (A) in R4/5, end point (B) in R2/3
    // {
    //  generate an arc from A to next point
    //   next point: if A, B in same quadrant then next = B
    //                else next = point on edge of quadrant widdershins
    //   Arc generation: spot quarter circles
    //  step A to end point
    // } repeatwhile A != B

    Draw::PathComponent* path = plot_path_components(job);
    *path++ = Draw::DrawOp_Move;
    *path++ = centre.x + pointA.x;
    *path++ = centre.y + pointA.y;

    for (;;) {
        Draw::Point segment(pointB);

        const Quadrant quadA = quadrant(pointA);
        const Quadrant quadB = quadrant(pointB);

        if (quadA != quadB || needsBoundaryBefore(pointA, segment))
            segment = boundaryForQuadrant(quadA, radius);

        // `22`
        if (pointA.x == zero || pointA.y == zero) {
            Draw::Point ctrl1, ctrl2;
            quarterControls(pointA, radius, kQuarter, ctrl1, ctrl2);

            *path++ = Draw::DrawOp_Bezier;
            *path++ = centre.x + ctrl1.x;
            *path++ = centre.y + ctrl1.y;
            *path++ = centre.x + ctrl2.x;
            *path++ = centre.y + ctrl2.y;
        } else {
            // `06` This is weird, but I think it's more precise with integer
            // maths than the usual Bezier conversions.

            // scale back down to OS units.
            Point<OS::Unit> a = Point<OS::Unit>(pointA.x.toIntTruncated(),
                                                pointA.y.toIntTruncated());
            Point<OS::Unit> b = Point<OS::Unit>(segment.x.toIntTruncated(),
                                                segment.y.toIntTruncated());

            // r9 = radius^2 + AxBx+AyBy (r^2 + dot-product) (unit = OS::Unit^2)
            OS::BigUnit r9 = radiusSq + a.x.mul64(b.x) + a.y.mul64(b.y);

            // now calculate 64 bit value for 2.radius^2.r9 (unit = OS::Unit^4)
            OS::BigUnit t = r9.mul(radiusSq) * 2;

            // numerator = 4 * (sqrt(2 * r^2 * r9) - r9) (unit = OS::Unit^2)
            OS::BigUnit numerator = (t.sqrt() - r9) * 4;

            // Divisor: 3 * (AxBy - AyBx) (unit = OS::Unit^2)
            OS::BigUnit divisor = (a.x.mul64(b.y) - a.y.mul64(b.x)) * 3;

            if (divisor == 0)
                break;
            if (divisor < 0)
                divisor = -divisor;

            Base::Fixed<16> k = divideAndScale(numerator, divisor);
            if (k.raw() < 0)
                k = -k;

            Draw::Point ctrl1 = Draw::Point(pointA.x - pointA.y.mul(k),
                                            pointA.y + pointA.x.mul(k));

            Draw::Point ctrl2 = Draw::Point(segment.x + segment.y.mul(k),
                                            segment.y - segment.x.mul(k));

            *path++ = Draw::DrawOp_Bezier;
            *path++ = centre.x + ctrl1.x;
            *path++ = centre.y + ctrl1.y;
            *path++ = centre.x + ctrl2.x;
            *path++ = centre.y + ctrl2.y;
        }

        *path++ = centre.x + segment.x;
        *path++ = centre.y + segment.y;

        pointA = segment;
        if (pointA == pointB)
            break;
    }

    return path;
}

MyError plot_linebothends(const Point<OS::Unit>& p0,
                          const Point<OS::Unit>& p1,
                          const Point<OS::Unit>& p2,
                          CoreWS& ws)
{
    (void)p2;
    if (!ws.currentJob())
        return nullptr;

    JobWS& job = *(JobWS*)ws.currentJob();
    Draw::Path path = plot_generate_line_path(job, p0, p1);
    return plot_strokeit(path, job, ws);
}

MyError plot_linestartonly(const Point<OS::Unit>& p0,
                           const Point<OS::Unit>& p1,
                           const Point<OS::Unit>& p2,
                           CoreWS& ws)
{
    Point<OS::Unit> q0(p0);
    plot_noend(q0, p1);
    return plot_linebothends(q0, p1, p2, ws);
}

MyError plot_lineendonly(const Point<OS::Unit>& p0,
                         const Point<OS::Unit>& p1,
                         const Point<OS::Unit>& p2,
                         CoreWS& ws)
{
    Point<OS::Unit> q1(p1);
    plot_nostart(q1, p0);
    return plot_linebothends(p0, q1, p2, ws);
}

MyError plot_linenoends(const Point<OS::Unit>& p0,
                        const Point<OS::Unit>& p1,
                        const Point<OS::Unit>& p2,
                        CoreWS& ws)
{
    Point<OS::Unit> q0(p0);
    Point<OS::Unit> q1(p1);
    plot_nostart(q1, q0);
    plot_noend(q0, q1);
    return plot_linebothends(q0, q1, p2, ws);
}

MyError plot_line(const Point<OS::Unit>& p0,
                  const Point<OS::Unit>& p1,
                  const Point<OS::Unit>& p2,
                  CoreWS& ws)
{
    return plot_linebothends(p0, p1, p2, ws);
}

#if defined(RealDottedLines) && RealDottedLines
MyError plot_dottedbothends(const Point<OS::Unit>& p0,
                            const Point<OS::Unit>& p1,
                            const Point<OS::Unit>& p2,
                            CoreWS& ws)
{
    (void)p2;
    if (!ws.currentJob())
        return nullptr;

    JobWS& job = *(JobWS*)ws.currentJob();
    MyError err = plot_generate_dot_dash(job, ws);
    if (err != nullptr)
        return err;

    Draw::Path path = plot_generate_line_path(job, p0, p1);
    err = plot_strokeit(path, job, ws);
    job.plot().clearDashStyle();
    return err;
}

MyError plot_dottedstartonly(const Point<OS::Unit>& p0,
                             const Point<OS::Unit>& p1,
                             const Point<OS::Unit>& p2,
                             CoreWS& ws)
{
    Point<OS::Unit> q0(p0);
    plot_noend(q0, p1);
    return plot_dottedbothends(q0, p1, p2, ws);
}

MyError plot_dottedendonly(const Point<OS::Unit>& p0,
                           const Point<OS::Unit>& p1,
                           const Point<OS::Unit>& p2,
                           CoreWS& ws)
{
    Point<OS::Unit> q1(p1);
    plot_nostart(q1, p0);
    return plot_dottedbothends(p0, q1, p2, ws);
}

MyError plot_dottednoends(const Point<OS::Unit>& p0,
                          const Point<OS::Unit>& p1,
                          const Point<OS::Unit>& p2,
                          CoreWS& ws)
{
    Point<OS::Unit> q0(p0);
    Point<OS::Unit> q1(p1);
    plot_nostart(q1, q0);
    plot_noend(q0, q1);
    return plot_dottedbothends(q0, q1, p2, ws);
}

MyError plot_dotted(const Point<OS::Unit>& p0,
                    const Point<OS::Unit>& p1,
                    const Point<OS::Unit>& p2,
                    CoreWS& ws)
{
    return plot_dottedbothends(p0, p1, p2, ws);
}
#endif

MyError plot_strokecircle(const Point<OS::Unit>& p0,
                          const Point<OS::Unit>& p1,
                          const Point<OS::Unit>& p2,
                          CoreWS& ws)
{
    (void)p2;
    if (!ws.currentJob())
        return nullptr;

    JobWS& job = *(JobWS*)ws.currentJob();
    Draw::Path path = plot_generate_circle_path(job, p0, p1);
    return plot_strokeit(path, job, ws);
}

MyError plot_fillcircle(const Point<OS::Unit>& p0,
                        const Point<OS::Unit>& p1,
                        const Point<OS::Unit>& p2,
                        CoreWS& ws)
{
    (void)p2;
    if (!ws.currentJob())
        return nullptr;

    JobWS& job = *(JobWS*)ws.currentJob();
    Draw::Path path = plot_generate_circle_path(job, p0, p1);
    return plot_fillit(path, job, ws);
}

MyError plot_strokearc(const Point<OS::Unit>& p0,
                       const Point<OS::Unit>& p1,
                       const Point<OS::Unit>& p2,
                       CoreWS& ws)
{
    if (!ws.currentJob())
        return nullptr;

    JobWS& job = *(JobWS*)ws.currentJob();
    Draw::PathComponent* end = plot_generate_arc_path(job, p0, p1, p2);
    *end = Draw::DrawOp_End;
    return plot_strokeit(plot_path(job), job, ws);
}

MyError plot_fillchord(const Point<OS::Unit>& p0,
                       const Point<OS::Unit>& p1,
                       const Point<OS::Unit>& p2,
                       CoreWS& ws)
{
    if (!ws.currentJob())
        return nullptr;

    JobWS& job = *(JobWS*)ws.currentJob();
    Draw::PathComponent* end = plot_generate_arc_path(job, p0, p1, p2);
    *end++ = Draw::DrawOp_CloseWithLine;
    *end = Draw::DrawOp_End;
    return plot_fillit(plot_path(job), job, ws);
}

MyError plot_fillsector(const Point<OS::Unit>& p0,
                        const Point<OS::Unit>& p1,
                        const Point<OS::Unit>& p2,
                        CoreWS& ws)
{
    if (!ws.currentJob())
        return nullptr;

    JobWS& job = *(JobWS*)ws.currentJob();
    Draw::Point centre(Draw::fromOSUnit(p2));
    Draw::PathComponent* end = plot_generate_arc_path(job, p0, p1, p2);
    *end++ = Draw::DrawOp_Line;
    *end++ = centre.x;
    *end++ = centre.y;
    *end++ = Draw::DrawOp_CloseWithLine;
    *end = Draw::DrawOp_End;
    return plot_fillit(plot_path(job), job, ws);
}

MyError plot_strokeellipse(const Point<OS::Unit>& p0,
                           const Point<OS::Unit>& p1,
                           const Point<OS::Unit>& p2,
                           CoreWS& ws)
{
    if (!ws.currentJob())
        return nullptr;

    JobWS& job = *(JobWS*)ws.currentJob();
    Draw::Path path = plot_generate_ellipse_path(job, p0, p1, p2);
    return plot_strokeit(path, job, ws);
}

MyError plot_fillellipse(const Point<OS::Unit>& p0,
                         const Point<OS::Unit>& p1,
                         const Point<OS::Unit>& p2,
                         CoreWS& ws)
{
    if (!ws.currentJob())
        return nullptr;

    JobWS& job = *(JobWS*)ws.currentJob();
    Draw::Path path = plot_generate_ellipse_path(job, p0, p1, p2);
    return plot_fillit(path, job, ws);
}

MyError plot_parallelogram(const Point<OS::Unit>& p0,
                           const Point<OS::Unit>& p1,
                           const Point<OS::Unit>& p2,
                           CoreWS& ws)
{
    if (!ws.currentJob())
        return nullptr;

    JobWS& job = *(JobWS*)ws.currentJob();
    Draw::PathComponent* path = plot_path_components(job);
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
    path[7] = s0.x;
    path[8] = s0.y;
    path[9] = Draw::DrawOp_Line;
    path[10] = s2.x + s0.x - s1.x;
    path[11] = s2.y + s0.y - s1.y;
    path[12] = Draw::DrawOp_CloseWithLine;
    path[13] = Draw::DrawOp_End;

    return plot_fillit(plot_path(job), job, ws);
}

MyError plot_rectangle(const Point<OS::Unit>& p0,
                       const Point<OS::Unit>& p1,
                       const Point<OS::Unit>& p2,
                       CoreWS& ws)
{
    (void)p2;
    if (!ws.currentJob())
        return nullptr;

    JobWS& job = *(JobWS*)ws.currentJob();
    Draw::PathComponent* path = plot_path_components(job);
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
    path[9] = Draw::DrawOp_Line;
    path[10] = s1.x;
    path[11] = s0.y;
    path[12] = Draw::DrawOp_CloseWithLine;
    path[13] = Draw::DrawOp_End;

    return plot_fillit(plot_path(job), job, ws);
}

MyError plot_triangle(const Point<OS::Unit>& p0,
                      const Point<OS::Unit>& p1,
                      const Point<OS::Unit>& p2,
                      CoreWS& ws)
{
    if (!ws.currentJob())
        return nullptr;

    JobWS& job = *(JobWS*)ws.currentJob();
    Draw::PathComponent* path = plot_path_components(job);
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
    path[7] = s0.x;
    path[8] = s0.y;
    path[9] = Draw::DrawOp_CloseWithLine;
    path[10] = Draw::DrawOp_End;

    return plot_fillit(plot_path(job), job, ws);
}

MyError plot_point(const Point<OS::Unit>& p0,
                   const Point<OS::Unit>& p1,
                   const Point<OS::Unit>& p2,
                   CoreWS& ws)
{
    (void)p1;
    Point<OS::Unit> bottomLeft(p0);
    bottomLeft -= Offset<OS::Unit>(OS::Unit(1), OS::Unit(1));
    Rect<OS::Unit> pixel(bottomLeft, Size<OS::Unit>(OS::Unit(2), OS::Unit(2)));
    return plot_rectangle(Point<OS::Unit>(pixel.x1, pixel.y1),
                          Point<OS::Unit>(pixel.x0, pixel.y0),
                          p2,
                          ws);
}

MyError plot_fillclipbox(CoreWS& ws)
{
    CoreJobWS* coreJobWS = ws.currentJob();
    if (coreJobWS == nullptr)
        return nullptr;
    if ((coreJobWS->disabled & Disabled_NullClip) != 0u)
        return nullptr;

    return vdu_counted_string(ws, plot_clgstring);
}
