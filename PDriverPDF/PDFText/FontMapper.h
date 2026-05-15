#ifndef PDRIVERPDF_PDFTEXT_FONTMAPPER_H
#define PDRIVERPDF_PDFTEXT_FONTMAPPER_H

#include "ByteLookup.h"

#include "AcornFont/AcornFontFace.h"
#include "AcornFont/Encoding.h"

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

namespace PDFText {

struct GlyphCodeMapEntry
{
    uint32_t character;
    uint32_t glyphCode;
};

class PreparedRun
{
public:
    PreparedRun();
    ~PreparedRun();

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
    PreparedRun(const PreparedRun&);
    PreparedRun& operator=(const PreparedRun&);

    const uint8_t*     m_text;
    uint8_t*           m_alloc;
    uint32_t           m_length;
    uint32_t           m_codeunitBytes;
    PDF::FontRecord*   m_fontRecord;
};

class FontMapper
{
public:
    FontMapper();

    void reset();
    bool loaded() const { return m_fontFaceLoaded; }

    MyError selectFont(PDF::Document& document,
                       FontHandle font,
                       const Font::Identifier& identifier,
                       AcornFont::SimpleEncoding encoding,
                       Font::FindTransform& fontTransform,
                       bool& fontTransformUsed);

    MyError prepareTextRun(const uint8_t* renderChunk,
                           uint32_t length,
                           uint32_t codeunitBytes,
                           bool needsPositioning,
                           bool reverseCID,
                           PDF::FontRecord* baseFontRecord,
                           PDF::FontRecord* winAnsiFontRecord,
                           PreparedRun& run);

private:
    MyError registerWinAnsiFont();
    MyError registerCIDFallbackFont();
    MyError loadGlyphCodeMap(FontHandle font);
    bool glyphCodeForCharacter(uint32_t character, uint32_t& glyphCode) const;
    MyError ensureWinAnsiGlyphs(const uint8_t* bytes,
                                uint32_t length,
                                bool utf8Text,
                                bool& complete);
    MyError tryPrepareWinAnsiRun(const uint8_t* renderChunk,
                                 uint32_t length,
                                 bool utf8Text,
                                 bool needsPositioning,
                                 PDF::FontRecord* winAnsiFontRecord,
                                 PreparedRun& run);
    MyError ensureCIDGlyphs(const uint8_t* bytes,
                            uint32_t length,
                            bool utf8Text,
                            bool& complete);
    MyError tryPrepareUTF8CIDRun(const uint8_t* renderChunk,
                                 uint32_t length,
                                 bool reverseCID,
                                 PreparedRun& run);
    MyError tryPrepareByteCIDRun(const uint8_t* renderChunk,
                                 uint32_t length,
                                 bool reverseCID,
                                 PreparedRun& run);
    void updateCIDEncodingMap();
    bool canUseCIDFallbackString(const uint8_t* bytes, uint32_t length) const;

    FontMapper(const FontMapper&);
    FontMapper& operator=(const FontMapper&);

    PDF::Document*          m_document;
    AcornFont::SimpleEncoding m_simpleEncoding;
    AcornFont::AcornFontFace m_fontFace;
    bool                    m_fontFaceLoaded;
    PDF::Type1CFontRecord*  m_winAnsiFontRecord;
    PDF::CIDType0CFontRecord* m_cidFontRecord;

    // Source byte -> Acorn glyph code from Font_EnumerateCharacters. Used
    // when the text can be emitted through a simple 8-bit PDF font.
    ByteLookup<uint32_t>    m_glyphCodeForByte;

    // Sparse source character -> Acorn glyph code fallback for UTF-8 and
    // other non-byte source values.
    RLib::Vector<GlyphCodeMapEntry> m_glyphCodeMap;

    // Source byte -> Unicode CID for Type0 fallback output. This is separate
    // from the glyph-code map because the bytes written to a CID PDF string
    // are Unicode CIDs, not Acorn glyph codes.
    ByteLookup<uint16_t>    m_cidForByte;
};

} // namespace PDFText

#endif
