#include "Core/PDriver.h"

#include "CIDSubset.h"

#include <string.h>

namespace PDFFont {

CIDSubset::CIDSubset()
{
}

CIDSubset::~CIDSubset()
{
    for (uint32_t i = 0; i < m_glyphs.size(); ++i)
        delete m_glyphs[i].glyph;
}

Glyph* CIDSubset::addGlyph(uint16_t cid,
                           uint32_t unicode,
                           const GlyphMetrics& metrics)
{
    for (uint32_t i = 0; i < m_glyphs.size(); ++i) {
        if (m_glyphs[i].cid == cid)
            return m_glyphs[i].glyph;
    }

    const char* name = ".notdef";
    size_t nameLength = strlen(name);
    char* nameCopy = new char[nameLength + 1];
    if (nameCopy == nullptr)
        return nullptr;
    memcpy(nameCopy, name, nameLength + 1);

    Glyph* glyph = new Glyph(nameCopy, 0, metrics);
    if (glyph == nullptr) {
        delete[] nameCopy;
        return nullptr;
    }

    CIDGlyphEntry entry;
    entry.cid = cid;
    entry.unicode = unicode;
    entry.glyph = glyph;
    if (!m_glyphs.append(entry)) {
        delete glyph;
        return nullptr;
    }

    return glyph;
}

uint16_t CIDSubset::maxCID() const
{
    uint16_t max = 0;
    for (uint32_t i = 0; i < m_glyphs.size(); ++i) {
        if (m_glyphs[i].cid > max)
            max = m_glyphs[i].cid;
    }

    return max;
}

int32_t CIDSubset::widthAt(uint32_t index) const
{
    if (index >= m_glyphs.size())
        return 0;

    return m_glyphs[index].glyph->metrics().advanceWidth;
}

int32_t CIDSubset::defaultWidth() const
{
    if (m_glyphs.empty())
        return 0;

    return m_glyphs[0].glyph->metrics().advanceWidth;
}

void CIDSubset::fontBBox(int32_t& x0, int32_t& y0, int32_t& x1, int32_t& y1) const
{
    if (m_glyphs.empty()) {
        x0 = 0;
        y0 = 0;
        x1 = 0;
        y1 = 0;
        return;
    }

    Geometry::Rect<int32_t> bbox(m_glyphs[0].glyph->metrics().bbox);

    for (uint32_t i = 1; i < m_glyphs.size(); ++i)
        bbox.unionWith(m_glyphs[i].glyph->metrics().bbox);

    x0 = bbox.x0;
    y0 = bbox.y0;
    x1 = bbox.x1;
    y1 = bbox.y1;
}

} // namespace PDFFont
