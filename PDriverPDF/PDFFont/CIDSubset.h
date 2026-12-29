#ifndef PDRIVERPDF_FONT_CIDSUBSET_H
#define PDRIVERPDF_FONT_CIDSUBSET_H

#include "AcornFont/Subset.h"

#include "RLibX/Utils/SortedVectorMap.h"
#include "RLibX/Utils/Vector.h"

namespace PDFFont {

struct CIDGlyphEntry
{
    uint16_t          cid;
    uint32_t          unicode;
    uint32_t          sourceGlyph;
    AcornFont::Glyph* glyph;
};

struct CIDGlyphKey
{
    uint32_t glyphCode;
    uint32_t unicode;
    int32_t  width;

    bool operator<(const CIDGlyphKey& rhs) const
    {
        if (glyphCode != rhs.glyphCode)
            return glyphCode < rhs.glyphCode;
        if (unicode != rhs.unicode)
            return unicode < rhs.unicode;
        return width < rhs.width;
    }

    bool operator==(const CIDGlyphKey& rhs) const
    {
        return glyphCode == rhs.glyphCode && unicode == rhs.unicode && width == rhs.width;
    }
};

typedef RLib::SortedVectorMap<CIDGlyphKey, uint16_t> CIDGlyphMap;

struct CIDGlyphSource;

class CIDSubset
{
public:
    CIDSubset();
    ~CIDSubset();

    CIDGlyphMap* glyphMap(const Utils::String& outlinePath);

    // I hadn't considered the case of composite glyphs... 
    AcornFont::Glyph* addGlyph(uint16_t cid,
                               uint32_t unicode,
                               const AcornFont::GlyphMetrics& metrics,
                               uint32_t sourceGlyph = 0);

    uint32_t glyphCount() const { return m_glyphs.size(); }
    uint16_t cidAt(uint32_t index) const { return m_glyphs[index].cid; }
    uint32_t unicodeAt(uint32_t index) const { return m_glyphs[index].unicode; }
    uint32_t sourceGlyphAt(uint32_t index) const { return m_glyphs[index].sourceGlyph; }
    const AcornFont::Glyph* glyphAt(uint32_t index) const { return m_glyphs[index].glyph; }

    bool empty() const { return m_glyphs.empty(); }
    uint16_t maxCID() const;
    int32_t widthAt(uint32_t index) const;
    int32_t defaultWidth() const;
    Geometry::Rect<int32_t> fontBBox() const;

private:
    CIDSubset(const CIDSubset&);
    CIDSubset& operator=(const CIDSubset&);

    RLib::Vector<CIDGlyphEntry> m_glyphs;
    CIDGlyphSource*             m_sources;
};

} // namespace PDFFont

#endif
