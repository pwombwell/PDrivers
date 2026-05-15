#include "Core/PDriver.h"

#include "Glyph.h"

namespace AcornFont {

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
