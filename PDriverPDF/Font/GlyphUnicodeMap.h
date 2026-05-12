#ifndef PDRIVERPDF_FONT_GLYPHUNICODEMAP_H
#define PDRIVERPDF_FONT_GLYPHUNICODEMAP_H

#include "RLib/RLib.h"

namespace PDFFont {

class GlyphUnicodeMap
{
public:
    GlyphUnicodeMap();
    ~GlyphUnicodeMap();

    static uint32_t missing();

    bool set(uint32_t glyphCode, uint32_t unicode);
    bool get(uint32_t glyphCode, uint32_t& unicode) const;
    void clear();

private:
    enum
    {
        PageCount = 256,
        PageSize = 256
    };

    GlyphUnicodeMap(const GlyphUnicodeMap&);
    GlyphUnicodeMap& operator=(const GlyphUnicodeMap&);

    uint32_t* pageForCode(uint32_t glyphCode, bool create);

    uint32_t* m_pages[PageCount];
};

} // namespace PDFFont

#endif
