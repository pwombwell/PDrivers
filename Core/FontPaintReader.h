#ifndef FONTPAINTREADER_H
#define FONTPAINTREADER_H

#include "PDriver.h"

#include "FontPaintStream.h"

class FontPaintReader
{
public:
    FontPaintReader(const uint8_t* current,
                    Font::PaintFlag flags,
                    const uint8_t* end = nullptr)
        : m_stream(current, flags, end)
    {}

    bool atEnd() const { return m_stream.atEnd(); }
    FontPaintStream& stream() { return m_stream; }
    const FontPaintStream& stream() const { return m_stream; }
    MyError readNextChar(FontHandle font, uint32_t& ch);
    MyError readPrintableChunk(FontHandle font, uint32_t byteLimit, uint32_t& length);

private:
    FontPaintStream     m_stream;
    FontEncodingCache   m_encodingCache;
};

// `readnextchar`
inline MyError FontPaintReader::readNextChar(FontHandle font, uint32_t& ch)
{
    uint32_t raw = m_stream.peekUnsigned();

    // This mirrors FontSWI.s: readnextchar only inspects the font definition
    // when the raw character value is above &7F. For ASCII text, the encoding
    // is immaterial and no Font_ReadDefn call is made.
    if (raw > 0x7fu) {
        MyError err = m_encodingCache.lookup(font);
        if (err)
            return err;
    }

    ch = m_stream.nextChar(m_encodingCache.isUtf8());

    return nullptr;
}

// `fontswi_paint_scanprintables` stops at a control character or a full chunk.
inline MyError FontPaintReader::readPrintableChunk(FontHandle font,
                                                   uint32_t byteLimit,
                                                   uint32_t& length)
{
    const uint8_t* start = m_stream.current();
    length = 0;

    while (!atEnd() && length < byteLimit) {
        FontPaintReader next(*this);
        uint32_t ch;
        MyError err = next.readNextChar(font, ch);
        if (err)
            return err;

        uint32_t nextLength = (uint32_t)(next.m_stream.current() - start);
        if (ch < 32u || nextLength > byteLimit)
            break;

        *this = next;
        length = nextLength;
    }

    return nullptr;
}

#endif
