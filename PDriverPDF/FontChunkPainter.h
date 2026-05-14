#ifndef PDF_FONT_CHUNK_PAINTER_H
#define PDF_FONT_CHUNK_PAINTER_H

#include "Common/FontChunkPainter.h"

#include "AcornFont/Encoding.h"
#include "AcornFont/AcornFontFace.h"

#include "RLibX/Utils/Vector.h"

class JobWS;

namespace PDF {
class CIDType0CFontRecord;
class FontRecord;
class Type1CFontRecord;
}

#ifdef PSTextSpeedUps
#if PSTextSpeedUps
#define PDFTextSpeedUps 1
#endif
#endif

#ifndef PDFTextSpeedUps
#define PDFTextSpeedUps 0
#endif

struct PDFRiscosGlyphCodeMapEntry
{
    uint32_t character;
    uint32_t glyphCode;
};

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

public:
    virtual void resetCurrentFont();
    virtual bool changeFont(FontHandle font);
    virtual MyError selectFont(FontHandle font, const Font::ReadDefn& defn);
    virtual MyError fillRect(const Font::Rect& rect, uint32_t bbGGRR00);
    virtual MyError paintText(const FontChunkPaint& paint, uint32_t bbGGRR00);

private:
    MyError registerRiscosWinAnsiFont();
    MyError registerRiscosCIDFallbackFont();
    MyError loadRiscosGlyphCodeMap(FontHandle font);
    bool riscosGlyphCodeForCharacter(uint32_t character, uint32_t& glyphCode) const;
    MyError ensureRiscosWinAnsiGlyphs(const uint8_t* bytes,
                                      uint32_t length,
                                      bool utf8Text,
                                      bool& complete);
    MyError ensureRiscosCIDGlyphs(const uint8_t* bytes,
                                  uint32_t length,
                                  bool utf8Text,
                                  bool& complete);
    void updateRiscosCIDEncodingMap();
    bool canUseRiscosCIDFallbackString(const uint8_t* bytes, uint32_t length) const;

    PDFFontChunkPainter(const PDFFontChunkPainter&);
    PDFFontChunkPainter& operator=(const PDFFontChunkPainter&);

    JobWS&                  m_job;
    FontChunkPainter        m_painter;
    PDF::FontRecord*        m_fontRecord;
    PDF::FontRecord*        m_winAnsiFontRecord;
    PDF::Type1CFontRecord*  m_riscosWinAnsiFontRecord;
    PDF::CIDType0CFontRecord* m_riscosCIDFontRecord;
    AcornFont::SimpleEncoding m_simpleEncoding;
    AcornFont::AcornFontFace m_riscosFontFace;
    bool                    m_riscosFontFaceLoaded;
    bool                    m_riscosGlyphCodeAvailable[256];
    uint32_t                m_riscosGlyphCodeForCode[256];
    RLib::Vector<PDFRiscosGlyphCodeMapEntry> m_riscosGlyphCodeMap;
    bool                    m_riscosCIDCodeAvailable[256];
    uint16_t                m_riscosCIDForCode[256];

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
