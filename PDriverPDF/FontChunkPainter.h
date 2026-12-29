#ifndef PDF_FONT_CHUNK_PAINTER_H
#define PDF_FONT_CHUNK_PAINTER_H

#include "Common/FontChunkPainter.h"

#include "AcornFont/Encoding.h"
#include "PDFText/FontMapper.h"

#include "RLibX/Utils/ScopedPtr.h"

class JobWS;

namespace PDF {
class FontRecord;
}

#ifdef PSTextSpeedUps
#if PSTextSpeedUps
#define PDFTextSpeedUps 1
#endif
#endif

#ifndef PDFTextSpeedUps
#define PDFTextSpeedUps 0
#endif

class PDFFontChunkPainter : public FontChunkRenderer
{
public:
    PDFFontChunkPainter(JobWS& job);

    MyError startPass(uint32_t pass) { return m_painter.startPass(pass); }
    MyError endPass(uint32_t pass) { return m_painter.endPass(pass); }
    MyError paint(const uint8_t* chunk,
                  size_t length,
                  const Geometry::Point<OS::Millipoint>& position,
                  uint32_t pass)
    {
        return m_painter.paint(chunk, length, position, pass);
    }

    FontColourContext& colours() { return m_painter.colours(); }
    FontColourState& currentColourState() { return m_painter.currentColourState(); }
    void forgetGlyphAdvances(FontHandle font);

public:
    virtual void resetCurrentFont();
    virtual bool changeFont(FontHandle font);
    virtual MyError selectFont(FontHandle font, const Font::ReadDefn& defn);
    virtual MyError fillRect(const Font::Rect& rect, uint32_t bbGGRR00);
    virtual MyError paintText(const FontChunkPaint& paint, uint32_t bbGGRR00);

private:
    struct GlyphAdvance
    {
        uint64_t     m_key;
        uint32_t     m_generation;
        Font::Offset m_advance;
    };

    MyError glyphAdvance(FontHandle font, uint32_t codeunitBytes,
                         uint32_t first, uint32_t second, const uint8_t* bytes,
                         uint32_t length, Font::Offset& advance);
    MyError positionCIDRun(const FontChunkPaint& paint, const PDFText::PreparedRun& run,
                           uint32_t codeunitBytes, const Font::PaintTransform& matrix,
                           ScopedPtr<Font::Offset>& positions);

    PDFFontChunkPainter(const PDFFontChunkPainter&);
    PDFFontChunkPainter& operator=(const PDFFontChunkPainter&);

    JobWS&                  m_job;
    FontChunkPainter        m_painter;
    PDF::FontRecord*        m_fontRecord;
    PDF::FontRecord*        m_winAnsiFontRecord;
    PDFText::FontMapper     m_fontMapper;
    ScopedPtr<GlyphAdvance> m_glyphAdvances;
    uint32_t                m_fontGenerations[256];

    // Info about the currently-used font.
    // The chunk painter outputs PDF to transform the font (eg. for oblique),
    // rather than generating a second (set of) fonts.
    Font::PointSize         m_fontSize;
    bool                    m_fontTransformUsed;
    Font::FindTransform     m_fontTransform;

#if PDFTextSpeedUps
#else
    FontHandle               m_currentPDFFont;
#endif
};

#endif
