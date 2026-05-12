#include "Core/PDriver.h"

#include "Subset.h"

#include <string.h>

namespace PDFFont {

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

Glyph::Glyph(char* name, uint16_t sid, const GlyphMetrics& metrics)
    : m_name(name)
    , m_sid(sid)
    , m_metrics(metrics)
    , m_path()
{
}

Glyph::~Glyph()
{
    delete[] m_name;
}

SubsetCodeMap::SubsetCodeMap()
    : m_firstCode(0)
    , m_lastCode(0)
{
    for (uint32_t i = 0; i < 256; ++i) {
        m_codeToGlyph[i] = nullptr;
        m_codes[i] = 0;
    }
}

bool SubsetCodeMap::add(uint8_t code, Glyph* glyph, uint32_t index)
{
    if (index >= 256 || m_codeToGlyph[code] != nullptr)
        return false;

    m_codeToGlyph[code] = glyph;
    m_codes[index] = code;

    if (index == 0 || code < m_firstCode)
        m_firstCode = code;
    if (index == 0 || code > m_lastCode)
        m_lastCode = code;

    return true;
}

Subset::Subset()
    : m_codeMap()
    , m_glyphCount(0)
{
    for (uint32_t i = 0; i < 256; ++i)
        m_glyphs[i] = nullptr;
}

Subset::~Subset()
{
    for (uint32_t i = 0; i < m_glyphCount; ++i)
        delete m_glyphs[i];
}

Glyph* Subset::addGlyph(uint8_t code,
                        const char* name,
                        uint16_t sid,
                        const GlyphMetrics& metrics)
{
    Glyph* existing = m_codeMap.glyphForCode(code);
    if (existing != nullptr)
        return existing;
    if (m_glyphCount >= 256)
        return nullptr;

    size_t nameLength = strlen(name);
    char* nameCopy = new char[nameLength + 1];
    if (nameCopy == nullptr)
        return nullptr;
    memcpy(nameCopy, name, nameLength + 1);

    Glyph* glyph = new Glyph(nameCopy, sid, metrics);
    if (glyph == nullptr) {
        delete[] nameCopy;
        return nullptr;
    }

    if (!m_codeMap.add(code, glyph, m_glyphCount)) {
        delete glyph;
        return nullptr;
    }

    m_glyphs[m_glyphCount] = glyph;
    ++m_glyphCount;

    return glyph;
}

int32_t Subset::width(uint8_t code) const
{
    const Glyph* glyph = m_codeMap.glyphForCode(code);
    if (glyph == nullptr)
        return 0;

    return glyph->metrics().advanceWidth;
}

int32_t Subset::defaultWidth() const
{
    if (m_glyphCount == 0)
        return 0;

    return m_glyphs[0]->metrics().advanceWidth;
}

void Subset::fontBBox(int32_t& x0, int32_t& y0, int32_t& x1, int32_t& y1) const
{
    if (m_glyphCount == 0) {
        x0 = 0;
        y0 = 0;
        x1 = 0;
        y1 = 0;
        return;
    }

    Geometry::Rect<int32_t> bbox(m_glyphs[0]->metrics().bbox);

    for (uint32_t i = 1; i < m_glyphCount; ++i) {
        bbox.unionWith(m_glyphs[i]->metrics().bbox);
    }

    x0 = bbox.x0;
    y0 = bbox.y0;
    x1 = bbox.x1;
    y1 = bbox.y1;
}

} // namespace PDFFont
