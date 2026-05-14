#ifndef PDRIVERPDF_ACORNFONT_PDFEMBEDDER_H
#define PDRIVERPDF_ACORNFONT_PDFEMBEDDER_H

#include "AcornFontFace.h"
#include "Encoding.h"

#include "RLib/Font/FindTransform.h"
#include "RLib/Font/Identifier.h"
#include "RLib/Font.h"
#include "RLibX/Utils/Vector.h"

namespace PDF {
class CIDType0CFontRecord;
class Document;
class FontRecord;
class Type1CFontRecord;
}

namespace AcornFont {

struct PDFGlyphCodeMapEntry
{
    uint32_t character;
    uint32_t glyphCode;
};

class PDFPreparedTextRun
{
public:
    PDFPreparedTextRun();
    ~PDFPreparedTextRun();

    void reset(const uint8_t* text,
               uint32_t length,
               uint32_t codeunitBytes,
               PDF::FontRecord* fontRecord);
    void setAllocated(uint8_t* text,
                      uint32_t length,
                      uint32_t codeunitBytes,
                      PDF::FontRecord* fontRecord);

    const uint8_t* text() const { return m_text; }
    uint32_t length() const { return m_length; }
    uint32_t codeunitBytes() const { return m_codeunitBytes; }
    PDF::FontRecord* fontRecord() const { return m_fontRecord; }

private:
    PDFPreparedTextRun(const PDFPreparedTextRun&);
    PDFPreparedTextRun& operator=(const PDFPreparedTextRun&);

    const uint8_t*     m_text;
    uint8_t*           m_alloc;
    uint32_t           m_length;
    uint32_t           m_codeunitBytes;
    PDF::FontRecord*   m_fontRecord;
};

class PDFEmbedder
{
public:
    PDFEmbedder();

    void reset();
    bool loaded() const { return m_fontFaceLoaded; }

    MyError selectFont(PDF::Document& document,
                       FontHandle font,
                       const Font::Identifier& identifier,
                       SimpleEncoding encoding,
                       Font::FindTransform& fontTransform,
                       bool& fontTransformUsed);

    MyError prepareTextRun(const uint8_t* renderChunk,
                           uint32_t length,
                           uint32_t codeunitBytes,
                           bool needsPositioning,
                           bool reverseCID,
                           PDF::FontRecord* baseFontRecord,
                           PDF::FontRecord* winAnsiFontRecord,
                           PDFPreparedTextRun& run);

private:
    MyError registerWinAnsiFont();
    MyError registerCIDFallbackFont();
    MyError loadGlyphCodeMap(FontHandle font);
    bool glyphCodeForCharacter(uint32_t character, uint32_t& glyphCode) const;
    MyError ensureWinAnsiGlyphs(const uint8_t* bytes,
                                uint32_t length,
                                bool utf8Text,
                                bool& complete);
    MyError ensureCIDGlyphs(const uint8_t* bytes,
                            uint32_t length,
                            bool utf8Text,
                            bool& complete);
    void updateCIDEncodingMap();
    bool canUseCIDFallbackString(const uint8_t* bytes, uint32_t length) const;

    PDFEmbedder(const PDFEmbedder&);
    PDFEmbedder& operator=(const PDFEmbedder&);

    PDF::Document*          m_document;
    SimpleEncoding          m_simpleEncoding;
    AcornFontFace           m_fontFace;
    bool                    m_fontFaceLoaded;
    PDF::Type1CFontRecord*  m_winAnsiFontRecord;
    PDF::CIDType0CFontRecord* m_cidFontRecord;
    bool                    m_glyphCodeAvailable[256];
    uint32_t                m_glyphCodeForCode[256];
    RLib::Vector<PDFGlyphCodeMapEntry> m_glyphCodeMap;
    bool                    m_cidCodeAvailable[256];
    uint16_t                m_cidForCode[256];
};

} // namespace AcornFont

#endif
