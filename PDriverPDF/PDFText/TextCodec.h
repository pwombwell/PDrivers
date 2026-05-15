#ifndef PDRIVERPDF_PDFTEXT_TEXTCODEC_H
#define PDRIVERPDF_PDFTEXT_TEXTCODEC_H

#include "AcornFont/Encoding.h"

namespace PDFText {

// One logical character decoded from the source string. character is the
// original font-manager character value used to find the Acorn glyph; unicode
// and winAnsi are the PDF-facing encodings if the source encoding provides
// those mappings.
struct DecodedCodepoint
{
    uint32_t character;
    uint32_t unicode;
    uint8_t  winAnsi;
    bool     hasUnicode;
    bool     hasWinAnsi;
};

class TextReader
{
public:
    TextReader(const uint8_t* bytes,
               uint32_t length,
               AcornFont::SimpleEncoding encoding,
               bool utf8Text);

    bool next(DecodedCodepoint& codepoint);

private:
    bool nextUTF8(DecodedCodepoint& codepoint);
    bool nextByte(DecodedCodepoint& codepoint);

    const uint8_t*             m_bytes;
    uint32_t                   m_length;
    uint32_t                   m_pos;
    AcornFont::SimpleEncoding  m_encoding;
    bool                       m_utf8Text;
};

MyError makeWinAnsiString(const uint8_t* bytes,
                          uint32_t length,
                          AcornFont::SimpleEncoding encoding,
                          bool utf8Text,
                          const uint8_t*& mappedBytes,
                          uint8_t*& mappedAlloc,
                          uint32_t& mappedLength,
                          bool& mappable);

} // namespace PDFText

#endif
