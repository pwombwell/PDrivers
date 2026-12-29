#include "Core/PDriver.h"

#include "AcornFontFace.h"

#include "FontLoader.h"

#include <string.h>

namespace AcornFont {

static const uint32_t MaxCompositeDepth = 32;

AcornFontFace::AcornFontFace()
    : m_outlines()
    , m_metrics()
    , m_transformUsed(false)
{
    m_resolvedDirectory[0] = '\0';
    clearTransform();
}

bool AcornFontFace::load(const char* directory)
{
    return load(directory, 0);
}

bool AcornFontFace::load(FontHandle font,
                         const Font::Identifier& identifier,
                         uint32_t encoding)
{
    FontLoadResult loaded;
    FontLoader loader;
    if (!loader.load(loaded, font, identifier, encoding))
        return false;

    m_outlines.swap(loaded.outlines);
    m_metrics.swap(loaded.metrics);
    m_transformUsed = loaded.transformUsed;
    m_transform = loaded.transform;
    memcpy(m_resolvedDirectory,
           loaded.resolvedDirectory,
           sizeof(m_resolvedDirectory));

    return true;
}

bool AcornFontFace::load(const char* directory, uint32_t encoding)
{
    FontLoadResult loaded;
    FontLoader loader;
    if (!loader.load(loaded, directory, encoding))
        return false;

    m_outlines.swap(loaded.outlines);
    m_metrics.swap(loaded.metrics);
    m_transformUsed = loaded.transformUsed;
    m_transform = loaded.transform;
    memcpy(m_resolvedDirectory,
           loaded.resolvedDirectory,
           sizeof(m_resolvedDirectory));

    return true;
}

void AcornFontFace::clearTransform()
{
    m_transformUsed = false;
    m_transform = Font::FindTransform::identity();
}

int32_t AcornFontFace::scaled(int32_t value) const
{
    return (value * 1000) / m_outlines.designSize();
}

int32_t AcornFontFace::widthForCode(uint32_t sourceCode) const
{
    return m_metrics.widthForCode(sourceCode);
}

bool AcornFontFace::readGlyphPath(uint32_t sourceCode,
                                   GlyphMetrics& metrics,
                                   GlyphPath& path) const
{
    Geometry::Rect<int32_t> bbox;
    bbox.setEmpty();

    if (!readGlyphPath(sourceCode, 0, 0, bbox, path, 0))
        return false;
    if (!m_outlines.usesNonZeroWinding() && !path.convertEvenOddWinding())
        return false;

    metrics.advanceWidth = widthForCode(sourceCode);
    if (bbox.isEmpty())
        metrics.bbox.set(0, 0, 0, 0);
    else
        metrics.bbox = bbox;

    return true;
}

bool AcornFontFace::readGlyphPath(uint32_t sourceCode,
                                  int32_t xOffset,
                                  int32_t yOffset,
                                  Geometry::Rect<int32_t>& bbox,
                                  GlyphPath& path,
                                  uint32_t depth) const
{
    if (depth > MaxCompositeDepth)
        return false;

    Outlines::GlyphData glyphData = m_outlines.glyphData(sourceCode);
    const uint8_t* charStart = glyphData.data();
    if (charStart == nullptr)
        return false;

    if (charStart >= glyphData.end())
        return false;

    if (!glyphData.hasOutline())
        return false;

    Outlines::CompositeReference baseRef;
    Outlines::CompositeReference accentRef;
    bool hasBaseRef;
    bool hasAccentRef;
    if (!glyphData.readInitialCompositeReferences(baseRef,
                                                  hasBaseRef,
                                                  accentRef,
                                                  hasAccentRef))
        return false;

    if (hasBaseRef) {
        if (!readGlyphPath(baseRef.sourceCode,
                           xOffset + baseRef.offset.x,
                           yOffset + baseRef.offset.y,
                           bbox,
                           path,
                           depth + 1))
            return false;
    } else if (!readGlyphOutline(glyphData,
                                 xOffset,
                                 yOffset,
                                 bbox,
                                 path,
                                 depth)) {
        return false;
    }

    if (hasAccentRef) {
        if (!readGlyphPath(accentRef.sourceCode,
                           xOffset + accentRef.offset.x,
                           yOffset + accentRef.offset.y,
                           bbox,
                           path,
                           depth + 1))
            return false;
    }

    return true;
}

bool AcornFontFace::readGlyphOutline(const Outlines::GlyphData& glyphData,
                                     int32_t xOffset,
                                     int32_t yOffset,
                                     Geometry::Rect<int32_t>& bbox,
                                     GlyphPath& path,
                                     uint32_t depth) const
{
    if (glyphData.hasComposite())
        return true;

    Outlines::GlyphBounds bounds;
    if (!glyphData.readBounds(bounds))
        return false;

    Geometry::Rect<int32_t> glyphBBox;
    glyphBBox.set(scaled(bounds.x0 + xOffset),
                  scaled(bounds.y0 + yOffset),
                  scaled(bounds.x0 + bounds.width + xOffset),
                  scaled(bounds.y0 + bounds.height + yOffset));
    bbox.unionWith(glyphBBox);

    Outlines::GlyphData::PathCursor cursor = glyphData.pathCursor();
    bool pathOpen = false;
    for (;;) {
        Outlines::GlyphDrawOp op;
        Outlines::GlyphPoint p1;
        Outlines::GlyphPoint p2;
        Outlines::GlyphPoint p3;
        uint8_t opByte;
        if (!cursor.next(op, p1, p2, p3, opByte))
            return false;

        switch (op) {
        case Outlines::GlyphDrawOp_End:
            if (pathOpen && !path.closePath())
                return false;
            while ((opByte & 4) != 0) {
                if (!skipPath(cursor, opByte))
                    return false;
            }
            if ((opByte & 8) != 0) {
                if (!readTerminatorComposites(glyphData,
                                              cursor.ptr(),
                                              xOffset,
                                              yOffset,
                                              bbox,
                                              path,
                                              depth))
                    return false;
            }
            return true;

        case Outlines::GlyphDrawOp_MoveTo:
            if (pathOpen && !path.closePath())
                return false;
            if (!path.moveTo(scaled(p1.x + xOffset),
                             scaled(p1.y + yOffset)))
                return false;
            pathOpen = false;
            break;

        case Outlines::GlyphDrawOp_LineTo:
            if (!path.lineTo(scaled(p1.x + xOffset),
                             scaled(p1.y + yOffset)))
                return false;
            pathOpen = true;
            break;

        case Outlines::GlyphDrawOp_CurveTo:
            if (!path.curveTo(scaled(p1.x + xOffset),
                              scaled(p1.y + yOffset),
                              scaled(p2.x + xOffset),
                              scaled(p2.y + yOffset),
                              scaled(p3.x + xOffset),
                              scaled(p3.y + yOffset)))
                return false;
            pathOpen = true;
            break;
        }
    }
}

bool AcornFontFace::skipPath(Outlines::GlyphData::PathCursor& cursor,
                             uint8_t& terminator) const
{
    for (;;) {
        Outlines::GlyphDrawOp op;
        Outlines::GlyphPoint p1;
        Outlines::GlyphPoint p2;
        Outlines::GlyphPoint p3;
        if (!cursor.next(op, p1, p2, p3, terminator))
            return false;

        if (op == Outlines::GlyphDrawOp_End)
            return true;
    }
}

bool AcornFontFace::readTerminatorComposites(const Outlines::GlyphData& glyphData,
                                             const uint8_t* ptr,
                                             int32_t xOffset,
                                             int32_t yOffset,
                                             Geometry::Rect<int32_t>& bbox,
                                             GlyphPath& path,
                                             uint32_t depth) const
{
    for (;;) {
        Outlines::CompositeReference ref;
        bool finished;
        if (!glyphData.readCompositeInclusion(ptr, ref, finished))
            return false;
        if (finished)
            return true;

        if (!readGlyphPath(ref.sourceCode,
                           xOffset + ref.offset.x,
                           yOffset + ref.offset.y,
                           bbox,
                           path,
                           depth + 1))
            return false;
    }
}

} // namespace AcornFont
