#include "Core/PDriver.h"

#include "AcornFontFace.h"

#include "FontLoader.h"

#include "PDFFont/CIDSubset.h"

#include <string.h>

namespace AcornFont {

static const uint8_t CharFlag_12BitCoords = 1u << 0;
static const uint8_t CharFlag_Outline = 1u << 3;
static const uint8_t CharFlag_Composite = 1u << 4;
static const uint8_t CharFlag_Accent = 1u << 5;

class CharReader
{
public:
    CharReader(const uint8_t* ptr, const uint8_t* end, bool twelveBitCoords)
        : m_ptr(ptr)
        , m_end(end)
        , m_twelveBitCoords(twelveBitCoords)
    {}

    bool getCoords(int32_t& x, int32_t& y)
    {
        if (m_twelveBitCoords) {
            if (m_end - m_ptr < 3)
                return false;

            uint32_t b0 = m_ptr[0];
            uint32_t b1 = m_ptr[1];
            uint32_t b2 = m_ptr[2];
            x = int32_t((b0 << 20) | (b1 << 28)) >> 20;
            y = int32_t((b1 << 16) | (b2 << 24)) >> 20;
            m_ptr += 3;
            return true;
        }

        if (m_end - m_ptr < 2)
            return false;

        x = int8_t(*m_ptr++);
        y = int8_t(*m_ptr++);
        return true;
    }

    bool getByte(uint8_t& byte)
    {
        if (m_ptr >= m_end)
            return false;

        byte = *m_ptr++;
        return true;
    }

private:
    const uint8_t* m_ptr;
    const uint8_t* m_end;
    bool           m_twelveBitCoords;
};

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

bool AcornFontFace::load(const char* directory, uint32_t encoding)
{
    FontLoadResult loaded;
    FontLoader loader;
    if (!loader.load(loaded, directory, encoding))
        return false;

    Outlines outlines;
    Metrics  metrics;
    if (!outlines.load(loaded.outlines) ||
        !metrics.load(loaded.metrics))
        return false;

    m_outlines.swap(outlines);
    m_metrics.swap(metrics);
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

const uint8_t* AcornFontFace::charData(uint32_t sourceCode,
                                        uint32_t& chunkEnd) const
{
    return m_outlines.charData(sourceCode, chunkEnd);
}

bool AcornFontFace::readGlyphPath(uint32_t sourceCode,
                                   GlyphMetrics& metrics,
                                   GlyphPath& path) const
{
    uint32_t chunkEndOffset = 0;
    const uint8_t* charStart = charData(sourceCode, chunkEndOffset);
    if (charStart == nullptr)
        return false;

    const uint8_t* outlines = m_outlines.data();
    const uint8_t* end = outlines + chunkEndOffset;
    if (charStart >= end)
        return false;

    uint8_t flags = *charStart++;
    if ((flags & CharFlag_Outline) == 0)
        return false;
    if ((flags & (CharFlag_Composite | CharFlag_Accent)) != 0)
        return false;

    CharReader reader(charStart, end, (flags & CharFlag_12BitCoords) != 0);

    int32_t x0;
    int32_t y0;
    int32_t width;
    int32_t height;
    if (!reader.getCoords(x0, y0) || !reader.getCoords(width, height))
        return false;

    metrics.advanceWidth = widthForCode(sourceCode);
    metrics.bbox.set(scaled(x0),
                     scaled(y0),
                     scaled(x0 + width),
                     scaled(y0 + height));

    bool pathOpen = false;
    for (;;) {
        uint8_t opByte;
        if (!reader.getByte(opByte))
            return false;

        switch (opByte & 3) {
        case 0:
            if (pathOpen && !path.closePath())
                return false;
            return true;

        case 1: {
            if (pathOpen && !path.closePath())
                return false;
            int32_t x;
            int32_t y;
            if (!reader.getCoords(x, y))
                return false;
            if (!path.moveTo(scaled(x), scaled(y)))
                return false;
            pathOpen = false;
            break;
        }

        case 2: {
            int32_t x;
            int32_t y;
            if (!reader.getCoords(x, y))
                return false;
            if (!path.lineTo(scaled(x), scaled(y)))
                return false;
            pathOpen = true;
            break;
        }

        case 3: {
            int32_t x1;
            int32_t y1;
            int32_t x2;
            int32_t y2;
            int32_t x3;
            int32_t y3;
            if (!reader.getCoords(x1, y1) ||
                !reader.getCoords(x2, y2) ||
                !reader.getCoords(x3, y3))
                return false;
            if (!path.curveTo(scaled(x1), scaled(y1),
                              scaled(x2), scaled(y2),
                              scaled(x3), scaled(y3)))
                return false;
            pathOpen = true;
            break;
        }
        }
    }
}

bool AcornFontFace::addGlyphToSubset(uint32_t sourceCode,
                                      uint8_t subsetCode,
                                      const char* name,
                                      uint16_t sid,
                                      Subset& subset) const
{
    GlyphMetrics metrics;
    GlyphPath path;
    if (!readGlyphPath(sourceCode, metrics, path))
        return false;

    Glyph* glyph = subset.addGlyph(subsetCode, name, sid, metrics);
    if (glyph == nullptr)
        return false;

    for (uint32_t i = 0; i < path.count(); ++i) {
        const GlyphPathOp& op = path.op(i);
        switch (op.type) {
        case GlyphPathOp_MoveTo:
            if (!glyph->path().moveTo(op.p1.x, op.p1.y))
                return false;
            break;
        case GlyphPathOp_LineTo:
            if (!glyph->path().lineTo(op.p1.x, op.p1.y))
                return false;
            break;
        case GlyphPathOp_CurveTo:
            if (!glyph->path().curveTo(op.p1.x, op.p1.y,
                                       op.p2.x, op.p2.y,
                                       op.p3.x, op.p3.y))
                return false;
            break;
        case GlyphPathOp_ClosePath:
            if (!glyph->path().closePath())
                return false;
            break;
        }
    }

    return true;
}

bool AcornFontFace::addBlankGlyphToSubset(uint32_t sourceCode,
                                           uint8_t subsetCode,
                                           const char* name,
                                           uint16_t sid,
                                           Subset& subset) const
{
    GlyphMetrics metrics;
    metrics.advanceWidth = widthForCode(sourceCode);
    metrics.bbox.set(0, 0, 0, 0);

    return subset.addGlyph(subsetCode, name, sid, metrics) != nullptr;
}

bool AcornFontFace::addGlyphToCIDSubset(uint32_t sourceCode,
                                         uint16_t cid,
                                         uint32_t unicode,
                                         PDFFont::CIDSubset& subset) const
{
    GlyphMetrics metrics;
    GlyphPath path;
    if (!readGlyphPath(sourceCode, metrics, path))
        return false;

    Glyph* glyph = subset.addGlyph(cid, unicode, metrics);
    if (glyph == nullptr)
        return false;

    for (uint32_t i = 0; i < path.count(); ++i) {
        const GlyphPathOp& op = path.op(i);
        switch (op.type) {
        case GlyphPathOp_MoveTo:
            if (!glyph->path().moveTo(op.p1.x, op.p1.y))
                return false;
            break;
        case GlyphPathOp_LineTo:
            if (!glyph->path().lineTo(op.p1.x, op.p1.y))
                return false;
            break;
        case GlyphPathOp_CurveTo:
            if (!glyph->path().curveTo(op.p1.x, op.p1.y,
                                       op.p2.x, op.p2.y,
                                       op.p3.x, op.p3.y))
                return false;
            break;
        case GlyphPathOp_ClosePath:
            if (!glyph->path().closePath())
                return false;
            break;
        }
    }

    return true;
}

bool AcornFontFace::addBlankGlyphToCIDSubset(uint32_t sourceCode,
                                              uint16_t cid,
                                              uint32_t unicode,
                                              PDFFont::CIDSubset& subset) const
{
    GlyphMetrics metrics;
    metrics.advanceWidth = widthForCode(sourceCode);
    metrics.bbox.set(0, 0, 0, 0);

    return subset.addGlyph(cid, unicode, metrics) != nullptr;
}

} // namespace AcornFont
