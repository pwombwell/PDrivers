#ifndef PDRIVERPDF_FONT_CIDSUBSET_H
#define PDRIVERPDF_FONT_CIDSUBSET_H

#include "AcornFont/Subset.h"

#include "RLibX/Utils/Vector.h"

namespace PDFFont {

struct CIDGlyphEntry
{
    uint16_t          cid;
    uint32_t          unicode;
    AcornFont::Glyph* glyph;
};

class CIDSubset
{
public:
    CIDSubset();
    ~CIDSubset();

    // I hadn't considered the case of composite glyphs... 
    AcornFont::Glyph* addGlyph(uint16_t cid,
                               uint32_t unicode,
                               const AcornFont::GlyphMetrics& metrics);

    uint32_t glyphCount() const { return m_glyphs.size(); }
    uint16_t cidAt(uint32_t index) const { return m_glyphs[index].cid; }
    uint32_t unicodeAt(uint32_t index) const { return m_glyphs[index].unicode; }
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
};

} // namespace PDFFont

#endif
