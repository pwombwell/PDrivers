#include "Core/PDriver.h"

#include "AcornFontFace.h"

#include "FontLoader.h"

#include <string.h>

namespace AcornFont {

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
    Outlines::GlyphData glyphData = m_outlines.glyphData(sourceCode);
    const uint8_t* charStart = glyphData.data();
    if (charStart == nullptr)
        return false;

    if (charStart >= glyphData.end())
        return false;

    if (!glyphData.hasOutline())
        return false;
    if (glyphData.hasComposite() || glyphData.hasAccent())
        return false;

    Outlines::GlyphBounds bounds;
    if (!glyphData.readBounds(bounds))
        return false;

    metrics.advanceWidth = widthForCode(sourceCode);
    metrics.bbox.set(scaled(bounds.x0),
                     scaled(bounds.y0),
                     scaled(bounds.x0 + bounds.width),
                     scaled(bounds.y0 + bounds.height));

    Outlines::GlyphData::PathCursor cursor = glyphData.pathCursor();
    bool pathOpen = false;
    for (;;) {
        Outlines::GlyphDrawOp op;
        Outlines::GlyphPoint p1;
        Outlines::GlyphPoint p2;
        Outlines::GlyphPoint p3;
        if (!cursor.next(op, p1, p2, p3))
            return false;

        switch (op) {
        case Outlines::GlyphDrawOp_End:
            if (pathOpen && !path.closePath())
                return false;
            return true;

        case Outlines::GlyphDrawOp_MoveTo:
            if (pathOpen && !path.closePath())
                return false;
            if (!path.moveTo(scaled(p1.x), scaled(p1.y)))
                return false;
            pathOpen = false;
            break;

        case Outlines::GlyphDrawOp_LineTo:
            if (!path.lineTo(scaled(p1.x), scaled(p1.y)))
                return false;
            pathOpen = true;
            break;

        case Outlines::GlyphDrawOp_CurveTo:
            if (!path.curveTo(scaled(p1.x), scaled(p1.y),
                              scaled(p2.x), scaled(p2.y),
                              scaled(p3.x), scaled(p3.y)))
                return false;
            pathOpen = true;
            break;
        }
    }
}

} // namespace AcornFont
