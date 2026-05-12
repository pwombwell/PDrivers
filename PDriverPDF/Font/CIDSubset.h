#ifndef PDRIVERPDF_FONT_CIDSUBSET_H
#define PDRIVERPDF_FONT_CIDSUBSET_H

#include "Subset.h"

namespace PDFFont {

class CIDSubset
{
public:
    CIDSubset();
    ~CIDSubset();

    Glyph* addGlyph(uint16_t cid,
                    uint32_t unicode,
                    const GlyphMetrics& metrics);

    uint32_t glyphCount() const { return m_glyphCount; }
    uint16_t cidAt(uint32_t index) const { return m_cids[index]; }
    uint32_t unicodeAt(uint32_t index) const { return m_unicodes[index]; }
    const Glyph* glyphAt(uint32_t index) const { return m_glyphs[index]; }

    bool empty() const { return m_glyphCount == 0; }
    uint16_t maxCID() const;
    int32_t widthAt(uint32_t index) const;
    int32_t defaultWidth() const;
    void fontBBox(int32_t& x0, int32_t& y0, int32_t& x1, int32_t& y1) const;

private:
    CIDSubset(const CIDSubset&);
    CIDSubset& operator=(const CIDSubset&);

    uint16_t m_cids[256];
    uint32_t m_unicodes[256];
    Glyph*   m_glyphs[256];
    uint32_t m_glyphCount;
};

} // namespace PDFFont

#endif
