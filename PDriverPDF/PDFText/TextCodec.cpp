#include "Core/PDriver.h"

#include "TextCodec.h"

namespace PDFText {

TextReader::TextReader(const uint8_t* bytes,
                       uint32_t length,
                       uint32_t codeunitBytes,
                       const AcornFont::EncodingMap& encodingMap)
    : m_bytes(bytes)
    , m_length(length)
    , m_pos(0)
    , m_codeunitBytes(codeunitBytes)
    , m_encodingMap(encodingMap)
{
    if (m_codeunitBytes != 1 &&
        m_codeunitBytes != 2 &&
        m_codeunitBytes != 4)
        m_codeunitBytes = 1;
}

bool TextReader::next(DecodedCodepoint& codepoint)
{
    if (m_codeunitBytes == 1 && m_encodingMap.isUTF8())
        return nextUTF8(codepoint);

    return nextCodeunit(codepoint);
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
    return true;
}

bool TextReader::nextCodeunit(DecodedCodepoint& codepoint)
{
    if (m_pos >= m_length || m_pos + m_codeunitBytes > m_length)
        return false;

    codepoint.character = 0;
    codepoint.unicode = 0;
    codepoint.winAnsi = 0;
    codepoint.hasUnicode = false;
    codepoint.hasWinAnsi = false;

    uint32_t character = 0;
    for (uint32_t i = 0; i < m_codeunitBytes; ++i)
        character |= uint32_t(m_bytes[m_pos++]) << (i * 8);

    codepoint.character = character;
    codepoint.hasUnicode = m_encodingMap.unicodeForCharacter(character,
                                                             codepoint.unicode);
    return true;
}

MyError makeWinAnsiString(const uint8_t* bytes,
                          uint32_t length,
                          uint32_t codeunitBytes,
                          const AcornFont::EncodingMap& encodingMap,
                          const uint8_t*& mappedBytes,
                          uint8_t*& mappedAlloc,
                          uint32_t& mappedLength,
                          bool& mappable)
{
    (void)codeunitBytes;
    (void)encodingMap;

    mappedBytes = bytes;
    mappedAlloc = nullptr;
    mappedLength = length;
    mappable = false;
    return nullptr;
}

} // namespace PDFText
