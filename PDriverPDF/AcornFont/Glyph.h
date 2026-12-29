#ifndef PDRIVERPDF_ACORNFONT_GLYPH_H
#define PDRIVERPDF_ACORNFONT_GLYPH_H

#include "RLib/Geometry.h"
#include "RLibX/Utils/Vector.h"

namespace AcornFont {

enum GlyphPathOpType
{
    GlyphPathOp_MoveTo,
    GlyphPathOp_LineTo,
    GlyphPathOp_CurveTo,
    GlyphPathOp_ClosePath
};

struct GlyphPathOp
{
    GlyphPathOpType          type;
    Geometry::Point<int32_t> p1;
    Geometry::Point<int32_t> p2;
    Geometry::Point<int32_t> p3;
};

class GlyphPath
{
public:
    bool moveTo(int32_t x, int32_t y);
    bool lineTo(int32_t x, int32_t y);
    bool curveTo(int32_t x1, int32_t y1,
                 int32_t x2, int32_t y2,
                 int32_t x3, int32_t y3);
    bool closePath();
    bool convertEvenOddWinding();

    uint32_t count() const { return m_ops.size(); }
    const GlyphPathOp& op(uint32_t index) const { return m_ops[index]; }

private:
    void reverseContour(uint32_t move, uint32_t end);

    bool append(GlyphPathOpType type,
                int32_t x1, int32_t y1,
                int32_t x2, int32_t y2,
                int32_t x3, int32_t y3);

    RLib::Vector<GlyphPathOp> m_ops;
};

struct GlyphMetrics
{
    int32_t                  advanceWidth;
    Geometry::Rect<int32_t>  bbox;
};

} // namespace AcornFont

#endif
