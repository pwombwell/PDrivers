#ifndef CORE_FONTPAINTSTREAM_H
#define CORE_FONTPAINTSTREAM_H

#include "PDriver.h"

#include "RLib/Draw.h"

/*
 * Width-sensitive Font_Paint stream reader.
 *
 * This mirrors the original ARM readuint1/readint1/readint3/readRGB helpers,
 * but keeps the pointer and format flags together.
 */
class FontPaintStream
{
public:
    FontPaintStream(const uint8_t* current,
                    uint32_t flags,
                    const uint8_t* end = nullptr)
        : m_current(current)
        , m_end(end)
        , m_flags(flags)
    {}

    const uint8_t* current() const { return m_current; }
    void advance(uint32_t bytes) { m_current += bytes; }

    bool atEnd() const { return m_end != nullptr && m_current >= m_end; }

    bool is16Bit() const;
    bool is32Bit() const;

    uint32_t peekUnsigned(uint32_t* lengthOut = nullptr) const;
    uint32_t nextChar(bool isUtf8, uint32_t* lengthOut = nullptr);
    uint32_t printableLength(bool isUtf8) const;
    uint32_t readUnsigned();
    int32_t readSigned();
    int32_t readDelta();
    uint32_t readColour();
    Draw::Matrix readMatrix(bool hasTranslateTerms);
    OS::Millipoint readMillipoint();

private:
    uint32_t widthBits() const;

    const uint8_t* m_current;
    const uint8_t* m_end;
    uint32_t       m_flags;
};

#endif
