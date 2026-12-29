#include "Core/PDriver.h"

#include "CIDSubset.h"

#include "RLibX/Utils/String.h"

#include <string.h>

namespace PDFFont {

struct CIDGlyphSource
{
    CIDGlyphSource(const Utils::String& path, CIDGlyphSource* next)
        : m_path(path), m_next(next)
    {}

    CIDGlyphMap     m_glyphs;
    Utils::String   m_path;
    CIDGlyphSource* m_next;
};

CIDSubset::CIDSubset()
    : m_sources(nullptr)
{
}

CIDSubset::~CIDSubset()
{
    for (uint32_t i = 0; i < m_glyphs.size(); ++i)
        delete m_glyphs[i].glyph;

    while (m_sources != nullptr) {
        CIDGlyphSource* source = m_sources;
        m_sources = source->m_next;
        delete source;
    }
}

CIDGlyphMap* CIDSubset::glyphMap(const Utils::String& outlinePath)
{
    for (CIDGlyphSource* source = m_sources; source != nullptr; source = source->m_next) {
        if (source->m_path == outlinePath)
            return &source->m_glyphs;
    }

    CIDGlyphSource* source = new CIDGlyphSource(outlinePath, m_sources);
    if (source == nullptr)
        return nullptr;

    m_sources = source;
    return &source->m_glyphs;
}

AcornFont::Glyph* CIDSubset::addGlyph(uint16_t cid,
                                      uint32_t unicode,
                                      const AcornFont::GlyphMetrics& metrics,
                                      uint32_t sourceGlyph)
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

    AcornFont::Glyph* glyph = new AcornFont::Glyph(nameCopy, 0, metrics);
    if (glyph == nullptr) {
        delete[] nameCopy;
        return nullptr;
    }

    CIDGlyphEntry entry;
    entry.cid = cid;
    entry.unicode = unicode;
    entry.sourceGlyph = sourceGlyph;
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

Geometry::Rect<int32_t> CIDSubset::fontBBox() const
{
    Geometry::Rect<int32_t> bbox;
    bbox.setEmpty();

    if (m_glyphs.empty())
        return bbox;

    for (uint32_t i = 0; i < m_glyphs.size(); ++i)
        bbox.unionWith(m_glyphs[i].glyph->metrics().bbox);

    return bbox;
}

} // namespace PDFFont
