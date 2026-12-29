#include "Core/PDriver.h"

#include "Glyph.h"

#include "RLib/Constants/Draw.h"
#include "RLibX/Draw.h"
#include "RLibX/Utils/ScopedPtr.h"

namespace AcornFont {

typedef Geometry::Point<int32_t> OutlinePoint;

// Use a fraction of a CFF design unit for the temporary Draw polygon.
static const int32_t DrawUnitsPerDesignUnit = 16;

// A contour's range of original path operations and its temporary polygon.
// Both end indices are exclusive; area is twice the signed polygon area.
struct Contour {
    uint32_t move;
    uint32_t end;
    uint32_t firstPoint;
    uint32_t endPoint;
    int64_t  area;
};

static bool appendDrawPoint(RLib::Vector<Draw::PathComponent>& components,
                            const OutlinePoint& point)
{
    Draw::PathComponent x(Draw::Unit::fromRaw(point.x * DrawUnitsPerDesignUnit));
    Draw::PathComponent y(Draw::Unit::fromRaw(point.y * DrawUnitsPerDesignUnit));
    return components.append(x) && components.append(y);
}

static bool appendDrawContour(const GlyphPath& glyph, uint32_t move, uint32_t end,
                              RLib::Vector<Draw::PathComponent>& components)
{
    if (!components.append(Draw::DrawOp_Move) || !appendDrawPoint(components, glyph.op(move).p1))
        return false;

    for (uint32_t i = move + 1; i < end; ++i) {
        const GlyphPathOp& segment = glyph.op(i);
        if (segment.type == GlyphPathOp_CurveTo) {
            if (!components.append(Draw::DrawOp_Bezier) ||
                !appendDrawPoint(components, segment.p1) ||
                !appendDrawPoint(components, segment.p2) ||
                !appendDrawPoint(components, segment.p3))
                return false;
        } else if (!components.append(Draw::DrawOp_Line) || !appendDrawPoint(components, segment.p1)) {
            return false;
        }
    }
    return components.append(Draw::DrawOp_CloseWithLine);
}

// Flatten the cubic bezier to a series of straight line segments.
//
// This approximation is used only for containment and orientation tests;
// the original curves are reused in the generated glyph.
//
// Return false if appending a point fails.
static bool flattenDrawPath(Draw::Path input, ScopedPtr<Draw::PathComponent>& output)
{
    Draw::Unit flatness = Draw::Unit::fromRaw(DrawUnitsPerDesignUnit / 4);
    uint32_t size = 0;
    if (Draw::processPathSpecial(input, ProcessPath_Flatten, nullptr, flatness,
                                 Draw::Unit::zero(), nullptr, nullptr, DrawSpec_Count, size))
        return false;

    if (size < Draw::Path::OutputHeaderBytes || !output.allocate(size / sizeof(Draw::PathComponent)))
        return false;
    Draw::Path flattened(output.get());
    flattened.initialiseOutputBuffer(size);

    return !Draw::processPath(input, ProcessPath_Flatten, nullptr, flatness,
                              Draw::Unit::zero(), nullptr, nullptr, flattened);
}

static bool readContour(Draw::Path& flattened, Contour& contour,
                        RLib::Vector<OutlinePoint>& points)
{
    if (flattened.readOp() != Draw::DrawOp_Move)
        return false;

    contour.firstPoint = points.size();
    Draw::DrawOp next;
    do {
        Draw::Point point = flattened.readPoint();
        if (!points.append(OutlinePoint(point.x.raw(), point.y.raw())))
            return false;
        next = flattened.readOp();
    } while (next == Draw::DrawOp_Line);
    if (next != Draw::DrawOp_CloseWithLine && next != Draw::DrawOp_CloseWithGap)
        return false;

    contour.endPoint = points.size();
    contour.area = 0;
    OutlinePoint start = points[contour.endPoint - 1];
    for (uint32_t i = contour.firstPoint; i < contour.endPoint; ++i) {
        const OutlinePoint& end = points[i];
        contour.area += int64_t(start.x) * end.y - int64_t(end.x) * start.y;
        start = end;
    }
    return true;
}

// Determine whether a point lies inside a contour using the even-odd rule.
//
// Cast a horizontal ray from the test point towards positive X, toggling
// the inside flag each time the ray crosses a polygon edge. The contour
// is implicitly closed by joining its last point to its first.
//
// The half-open Y comparisons count a shared vertex once. Horizontal edges
// are ignored. Points lying exactly on the contour boundary are not reliably
// classified.
//
// Compare cross products instead of dividing to find where the edge crosses
// the horizontal ray.
static bool containsPoint(const RLib::Vector<OutlinePoint>& points,
                          const Contour& contour, const OutlinePoint& test)
{
    bool inside = false;
    OutlinePoint start = points[contour.endPoint - 1];

    for (uint32_t i = contour.firstPoint; i < contour.endPoint; ++i) {
        const OutlinePoint& end = points[i];

        if ((start.y > test.y) != (end.y > test.y)) {
            int64_t dy = int64_t(end.y) - start.y;
            int64_t left = (int64_t(test.x) - start.x) * dy;
            int64_t right = (int64_t(test.y) - start.y) * (int64_t(end.x) - start.x);

            if (dy > 0 ? left < right : left > right)
                inside = !inside;
        }

        start = end;
    }

    return inside;
}

static uint64_t contourSize(const Contour& contour)
{
    return contour.area < 0 ? -uint64_t(contour.area) : uint64_t(contour.area);
}

// Convert an even-odd glyph outline to non-zero winding for use in
// CFF Type 2 charstrings. Only Acorn v8 font files support even-odd via a flag.
//
// The even-odd rule determines whether a region is filled solely from
// the parity of the number of enclosing contours, irrespective of their
// direction. The non-zero rule instead accumulates signed crossings,
// so the direction of each contour is significant.
//
// For simple, non-intersecting contours, the two rules can be made
// equivalent by alternating contour direction according to nesting depth:
//
//     Depth 0: clockwise      (outer boundary)
//     Depth 1: anticlockwise  (hole)
//     Depth 2: clockwise      (island)
//     Depth 3: anticlockwise  (hole within island)
//
// Temporary polygonal approximations are used to determine contour
// orientation and containment. Only the direction of the original path
// operations is changed - all points are unchanged, just reordered.
//
// This is only supports simple, disjoint or strictly nested contours, and
// does not handle overlapping, touching or self-intersecting outlines.
//
// Return false on temporary allocation failure, leaving the original
// path unmodified.
bool GlyphPath::convertEvenOddWinding()
{
    RLib::Vector<Contour> contours;

    for (uint32_t move = 0; move < count();) {
        uint32_t end = move + 1;

        while (end < count() &&
               op(end).type != GlyphPathOp_MoveTo && op(end).type != GlyphPathOp_ClosePath)
            ++end;

        if (end > move + 1) {
            Contour contour = { move, end, 0, 0, 0 };

            if (!contours.append(contour))
                return false;
        }

        move = end;

        if (move < count() && op(move).type == GlyphPathOp_ClosePath)
            ++move;
    }

    // A single contour has no hole whose direction needs correcting.
    if (contours.size() < 2)
        return true;

    RLib::Vector<Draw::PathComponent> components;
    for (uint32_t i = 0; i < contours.size(); ++i) {
        if (!appendDrawContour(*this, contours[i].move, contours[i].end, components))
            return false;
    }
    if (!components.append(Draw::DrawOp_End))
        return false;

    ScopedPtr<Draw::PathComponent> output;
    if (!flattenDrawPath(Draw::Path(components.data()), output))
        return false;

    Draw::Path flattened(output.get());
    RLib::Vector<OutlinePoint> points;
    for (uint32_t i = 0; i < contours.size(); ++i) {
        if (!readContour(flattened, contours[i], points))
            return false;
    }

    if (flattened.op() != Draw::DrawOp_End)
        return false;

    // CFF uses non-zero winding. Alternate the direction of simple, nested
    // contours using Draw's polygons, keeping the original curves for CFF.
    for (uint32_t i = 0; i < contours.size(); ++i) {
        const Contour& contour = contours[i];
        bool hole = false;

        for (uint32_t j = 0; j < contours.size(); ++j) {
            const Contour& other = contours[j];

            if (contourSize(other) > contourSize(contour) &&
                containsPoint(points, other, points[contour.firstPoint]))
            {
                hole = !hole;
            }
        }
        if (hole ? contour.area < 0 : contour.area > 0)
            reverseContour(contour.move, contour.end);
    }

    return true;
}

// Reverse a contour in place without changing its geometric outline.
//
// For a cubic Bezier curve:
//
//     Original: P0, C1, C2, P3
//     Reversed: P3, C2, C1, P0
void GlyphPath::reverseContour(uint32_t move, uint32_t end)
{
    // Reverse each segment's endpoints and controls, then reverse their order.
    OutlinePoint start = op(move).p1;
    for (uint32_t i = move + 1; i < end; ++i) {
        GlyphPathOp& segment = m_ops[i];
        OutlinePoint previousStart = start;

        if (segment.type == GlyphPathOp_CurveTo) {
            // Exchange the endpoints and the two control points.
            start = segment.p3;
            segment.p3 = previousStart;
            OutlinePoint control = segment.p1;
            segment.p1 = segment.p2;
            segment.p2 = control;
        } else {
            // A straight line only requires its endpoints exchanged.
            start = segment.p1;
            segment.p1 = previousStart;
        }
    }
    m_ops[move].p1 = start;

    // Reverse the order of the drawing operations to reconnect the
    // individually reversed segments into a continuous contour.
    // The MoveTo and any explicit ClosePath remain in their positions.
    for (uint32_t first = move + 1, last = end - 1; first < last; ++first, --last) {
        GlyphPathOp segment = m_ops[first];
        m_ops[first] = m_ops[last];
        m_ops[last] = segment;
    }
}

bool GlyphPath::moveTo(int32_t x, int32_t y)
{
    return append(GlyphPathOp_MoveTo, x, y, 0, 0, 0, 0);
}

bool GlyphPath::lineTo(int32_t x, int32_t y)
{
    return append(GlyphPathOp_LineTo, x, y, 0, 0, 0, 0);
}

bool GlyphPath::curveTo(int32_t x1, int32_t y1,
                        int32_t x2, int32_t y2,
                        int32_t x3, int32_t y3)
{
    return append(GlyphPathOp_CurveTo, x1, y1, x2, y2, x3, y3);
}

bool GlyphPath::closePath()
{
    return append(GlyphPathOp_ClosePath, 0, 0, 0, 0, 0, 0);
}

bool GlyphPath::append(GlyphPathOpType type,
                       int32_t x1, int32_t y1,
                       int32_t x2, int32_t y2,
                       int32_t x3, int32_t y3)
{
    GlyphPathOp op;
    op.type = type;
    op.p1 = Geometry::Point<int32_t>(x1, y1);
    op.p2 = Geometry::Point<int32_t>(x2, y2);
    op.p3 = Geometry::Point<int32_t>(x3, y3);

    return m_ops.append(op);
}

} // namespace AcornFont
