#ifndef PDRIVERPDF_ACORNFONT_FONTFACE_H
#define PDRIVERPDF_ACORNFONT_FONTFACE_H

#include "Metrics.h"
#include "Outlines.h"
#include "Subset.h"

#include "RLib/Font/FindTransform.h"

namespace AcornFont {


class AcornFontFace
{
public:
    AcornFontFace();

    bool load(const char* directory);
    bool load(const char* directory, uint32_t encoding);
    void clearTransform();
    bool transformUsed() const { return m_transformUsed; }
    const Font::FindTransform& transform() const { return m_transform; }
    const char* resolvedDirectory() const { return m_resolvedDirectory; }

    bool readGlyphPath(uint32_t sourceCode,
                       GlyphMetrics& metrics,
                       GlyphPath& path) const;
    int32_t widthForCode(uint32_t sourceCode) const;

    int32_t designSize() const { return m_outlines.designSize(); }
    uint32_t glyphChunkCount() const { return m_outlines.glyphChunkCount(); }

private:
    AcornFontFace(const AcornFontFace&);
    AcornFontFace& operator=(const AcornFontFace&);

    int32_t scaled(int32_t value) const;
    const uint8_t* charData(uint32_t sourceCode,
                            uint32_t& chunkEnd) const;

    Outlines    m_outlines;
    Metrics     m_metrics;
    bool        m_transformUsed;
    Font::FindTransform m_transform;
    char        m_resolvedDirectory[768];
};

} // namespace AcornFont

#endif
