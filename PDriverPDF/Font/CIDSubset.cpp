#include "Core/PDriver.h"

#include "CIDSubset.h"

namespace PDFFont {

CIDSubset::CIDSubset()
    : m_glyphCount(0)
{
    for (uint32_t i = 0; i < 256; ++i) {
        m_cids[i] = 0;
        m_unicodes[i] = 0;
        m_glyphs[i] = nullptr;
    }
}

CIDSubset::~CIDSubset()
{
    for (uint32_t i = 0; i < m_glyphCount; ++i)
        delete m_glyphs[i];
}

Glyph* CIDSubset::addGlyph(uint16_t cid,
                           uint32_t unicode,
                           const GlyphMetrics& metrics)
{
    for (uint32_t i = 0; i < m_glyphCount; ++i) {
        if (m_cids[i] == cid)
            return m_glyphs[i];
    }

    if (m_glyphCount >= 256)
        return nullptr;

    Glyph* glyph = new Glyph(".notdef", 0, metrics);
    if (glyph == nullptr)
        return nullptr;

    m_cids[m_glyphCount] = cid;
    m_unicodes[m_glyphCount] = unicode;
    m_glyphs[m_glyphCount] = glyph;
    ++m_glyphCount;

    return glyph;
}

uint16_t CIDSubset::maxCID() const
{
    uint16_t max = 0;
    for (uint32_t i = 0; i < m_glyphCount; ++i) {
        if (m_cids[i] > max)
            max = m_cids[i];
    }

    return max;
}

int32_t CIDSubset::widthAt(uint32_t index) const
{
    if (index >= m_glyphCount)
        return 0;

    return m_glyphs[index]->metrics().advanceWidth;
}

int32_t CIDSubset::defaultWidth() const
{
    if (m_glyphCount == 0)
        return 0;

    return m_glyphs[0]->metrics().advanceWidth;
}

void CIDSubset::fontBBox(int32_t& x0, int32_t& y0, int32_t& x1, int32_t& y1) const
{
    if (m_glyphCount == 0) {
        x0 = 0;
        y0 = 0;
        x1 = 0;
        y1 = 0;
        return;
    }

    Geometry::Rect<int32_t> bbox(m_glyphs[0]->metrics().bbox);

    for (uint32_t i = 1; i < m_glyphCount; ++i)
        bbox.unionWith(m_glyphs[i]->metrics().bbox);

    x0 = bbox.x0;
    y0 = bbox.y0;
    x1 = bbox.x1;
    y1 = bbox.y1;
}

} // namespace PDFFont
