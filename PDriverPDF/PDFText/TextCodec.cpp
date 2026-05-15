#include "Core/PDriver.h"

#include "TextCodec.h"

#include "RLibX/Utils/ScopedPtr.h"

namespace PDFText {

TextReader::TextReader(const uint8_t* bytes,
                       uint32_t length,
                       AcornFont::SimpleEncoding encoding,
                       bool utf8Text)
    : m_bytes(bytes)
    , m_length(length)
    , m_pos(0)
    , m_encoding(encoding)
    , m_utf8Text(utf8Text)
{
}

bool TextReader::next(DecodedCodepoint& codepoint)
{
    if (m_utf8Text)
        return nextUTF8(codepoint);

    return nextByte(codepoint);
}

bool TextReader::nextUTF8(DecodedCodepoint& codepoint)
{
    if (m_pos >= m_length)
        return false;

    codepoint.character = 0;
    codepoint.unicode = 0;
    codepoint.winAnsi = 0;
    codepoint.hasUnicode = false;
    codepoint.hasWinAnsi = false;

    uint32_t first = m_bytes[m_pos++];
    uint32_t unicode = 0;
    if (first <= 0x7f) {
        unicode = first;
    } else {
        uint32_t need = 0;
        uint32_t value = 0;
        uint32_t minValue = 0;
        if ((first & 0xe0) == 0xc0) {
            need = 1;
            value = first & 0x1f;
            minValue = 0x80;
        } else if ((first & 0xf0) == 0xe0) {
            need = 2;
            value = first & 0x0f;
            minValue = 0x800;
        } else if ((first & 0xf8) == 0xf0) {
            need = 3;
            value = first & 0x07;
            minValue = 0x10000;
        } else {
            unicode = 0xfffd;
        }

        if (unicode == 0) {
            if (m_pos + need > m_length) {
                unicode = 0xfffd;
                m_pos = m_length;
            } else {
                for (uint32_t i = 0; i < need; ++i) {
                    uint32_t cont = m_bytes[m_pos];
                    if ((cont & 0xc0) != 0x80) {
                        unicode = 0xfffd;
                        break;
                    }
                    ++m_pos;
                    value = (value << 6) | (cont & 0x3f);
                }

                if (unicode == 0) {
                    if (value < minValue ||
                        value > 0x10ffff ||
                        (value >= 0xd800 && value <= 0xdfff))
                        unicode = 0xfffd;
                    else
                        unicode = value;
                }
            }
        }
    }

    codepoint.character = unicode;
    codepoint.unicode = unicode;
    codepoint.hasUnicode = true;
    codepoint.hasWinAnsi = AcornFont::mapUnicodeToWinAnsi(unicode,
                                                           codepoint.winAnsi);
    return true;
}

bool TextReader::nextByte(DecodedCodepoint& codepoint)
{
    if (m_pos >= m_length)
        return false;

    codepoint.character = 0;
    codepoint.unicode = 0;
    codepoint.winAnsi = 0;
    codepoint.hasUnicode = false;
    codepoint.hasWinAnsi = false;

    uint8_t sourceCode = m_bytes[m_pos++];
    codepoint.character = sourceCode;
    codepoint.hasUnicode = AcornFont::mapAcornLatinToUnicode(m_encoding,
                                                              sourceCode,
                                                              codepoint.unicode);
    codepoint.hasWinAnsi = AcornFont::mapAcornLatinToWinAnsi(m_encoding,
                                                              sourceCode,
                                                              codepoint.winAnsi);
    return true;
}

MyError makeWinAnsiString(const uint8_t* bytes,
                          uint32_t length,
                          AcornFont::SimpleEncoding encoding,
                          bool utf8Text,
                          const uint8_t*& mappedBytes,
                          uint8_t*& mappedAlloc,
                          uint32_t& mappedLength,
                          bool& mappable)
{
    mappedBytes = bytes;
    mappedAlloc = nullptr;
    mappedLength = length;
    mappable = false;

    if (!utf8Text && encoding == AcornFont::SimpleEncoding_None)
        return nullptr;

    ScopedPtr<uint8_t> mapped;
    if (!mapped.allocate(length))
        return MyError::OOM();

    TextReader reader(bytes, length, encoding, utf8Text);
    DecodedCodepoint codepoint;
    uint32_t outPos = 0;
    bool changed = false;
    while (reader.next(codepoint)) {
        if (!codepoint.hasWinAnsi)
            return nullptr;

        mapped[outPos] = codepoint.winAnsi;
        if (outPos >= length || codepoint.winAnsi != bytes[outPos])
            changed = true;
        ++outPos;
    }

    mappable = true;
    mappedLength = outPos;
    if (!changed && mappedLength == length)
        return nullptr;

    mappedBytes = mapped.get();
    mappedAlloc = mapped.release();
    return nullptr;
}

} // namespace PDFText
