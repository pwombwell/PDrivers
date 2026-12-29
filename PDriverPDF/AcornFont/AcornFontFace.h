#ifndef PDRIVERPDF_ACORNFONT_FONTFACE_H
#define PDRIVERPDF_ACORNFONT_FONTFACE_H

#include "Glyph.h"
#include "Metrics.h"
#include "Outlines.h"

#include "RLib/Font/FindTransform.h"
#include "RLib/Font/Identifier.h"

namespace AcornFont {

class AcornFontFace
{
public:
    AcornFontFace();

    bool load(FontHandle font,
              const Font::Identifier& identifier,
              uint32_t encoding);
    bool load(const char* directory);
    bool load(const char* directory, uint32_t encoding);

    void clearTransform();
    bool transformUsed() const { return m_transformUsed; }
    const Font::FindTransform& transform() const { return m_transform; }
    const char* resolvedDirectory() const { return m_resolvedDirectory; }
    const Utils::String& outlinePath() const { return m_outlines.sourcePath(); }
    const Metrics& metrics() const { return m_metrics; }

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
    bool readGlyphPath(uint32_t sourceCode,
                       int32_t xOffset,
                       int32_t yOffset,
                       Geometry::Rect<int32_t>& bbox,
                       GlyphPath& path,
                       uint32_t depth) const;
    bool readGlyphOutline(const Outlines::GlyphData& glyphData,
                          int32_t xOffset,
                          int32_t yOffset,
                          Geometry::Rect<int32_t>& bbox,
                          GlyphPath& path,
                          uint32_t depth) const;
    bool skipPath(Outlines::GlyphData::PathCursor& cursor,
                  uint8_t& terminator) const;
    bool readTerminatorComposites(const Outlines::GlyphData& glyphData,
                                  const uint8_t* ptr,
                                  int32_t xOffset,
                                  int32_t yOffset,
                                  Geometry::Rect<int32_t>& bbox,
                                  GlyphPath& path,
                                  uint32_t depth) const;

    Outlines    m_outlines;
    Metrics     m_metrics;
    bool        m_transformUsed;
    Font::FindTransform m_transform;
    char        m_resolvedDirectory[768];
};

} // namespace AcornFont

#endif
