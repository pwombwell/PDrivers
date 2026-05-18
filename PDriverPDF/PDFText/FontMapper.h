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

struct CIDMapEntry
{
    uint32_t character;
    uint32_t cid;
};

class SourceGlyphLookup
{
public:
    void clear();
    MyError set(uint32_t character, uint32_t glyphCode);
    bool find(uint32_t character, uint32_t& glyphCode) const;

private:
    // Fast path for the common 8-bit case. The key is the source character
    // value seen by the RISC OS Font Manager, and the value is the Acorn
    // outline glyph code returned by Font_EnumerateCharacters.
    ByteLookup<uint32_t> m_byteGlyphs;

    // Sparse fallback for source character values outside the byte range.
    RLib::Vector<GlyphCodeMapEntry> m_sparseGlyphs;
};

class SourceCIDLookup
{
public:
    void clear();
    MyError set(uint32_t character, uint32_t cid);
    bool find(uint32_t character, uint32_t& cid) const;

private:
    RLib::Vector<CIDMapEntry> m_sparseCIDs;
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
                                uint32_t codeunitBytes,
                                bool& complete);
    MyError tryPrepareWinAnsiRun(const uint8_t* renderChunk,
                                 uint32_t length,
                                 bool utf8Text,
                                 bool needsPositioning,
                                 PDF::FontRecord* winAnsiFontRecord,
                                 PreparedRun& run);
    MyError ensureCIDGlyphs(const uint8_t* bytes,
                            uint32_t length,
                            uint32_t codeunitBytes,
                            bool& complete);
    MyError tryPrepareCIDRun(const uint8_t* renderChunk,
                             uint32_t length,
                             uint32_t codeunitBytes,
                             bool reverseCID,
                             PreparedRun& run);

    FontMapper(const FontMapper&);
    FontMapper& operator=(const FontMapper&);

    PDF::Document*          m_document;
    AcornFont::SimpleEncoding m_simpleEncoding;
    AcornFont::AcornFontFace m_fontFace;
    bool                    m_fontFaceLoaded;
    PDF::Type1CFontRecord*  m_winAnsiFontRecord;
    PDF::CIDType0CFontRecord* m_cidFontRecord;

    SourceGlyphLookup      m_sourceGlyphs;
    SourceCIDLookup        m_sourceCIDs;
    AcornFont::EncodingMap m_encodingMap;
};

} // namespace PDFText

#endif
