#include "OutputBuffer.h"

#include "Core/OS.h"

#include "RLib/OS/Convert.h"
#include "RLib/OS/File.h"
#include "RLibX/Utils/Debug.h"
#include "RLibX/Utils/String.h"

#include <string.h>

// `bput_flush` - Write the buffered bytes as a sequential block.
MyError OutputBuffer::flush()
{
    if (m_col == 0)
        return nullptr;

    uint8_t count = m_col;
    m_col = 0;

    static uint32_t flushLogCount = 0;
    if (flushLogCount < 128) {
        debugLog("PDFDBG output flush idx=%u handle=%d count=%u written=%u",
                 flushLogCount,
                 m_file,
                 count,
                 (uint32_t)m_written);
        ++flushLogCount;
    }

    uint32_t unwritten;
    return OS::writeBlock(m_file, m_bytes, count, unwritten);
}

// `output_immstring`
// An immediate string in Acorn ARM code is one that immediately follows the
// instruction. The macro then jumps to PC + ceil(strlen).
MyError OutputBuffer::str(const char* s)
{
    MyError err = nullptr;

    while (*s && !err)
        err = bput(*s++);

    return err;
}

MyError OutputBuffer::str(const Utils::String& s)
{
    return str(s.c_str(), s.length());
}

MyError OutputBuffer::str(const char* s, size_t len)
{
    MyError err;

    // If the buffer would fill, flush it now.
    if (m_col + len > OUTPUT_BUFFER_SIZE) {
        if ((err = flush()) != nullptr)
            return err;
    }

    // If we're writing a reasonably large chunk, it'd be pointless to
    // copy then immediately flush - just write the block directly.
    if (len > OUTPUT_BUFFER_SIZE/2) {
        static uint32_t directLogCount = 0;
        if (directLogCount < 128) {
            debugLog("PDFDBG output direct idx=%u handle=%d len=%u written=%u",
                     directLogCount,
                     m_file,
                     (uint32_t)len,
                     (uint32_t)m_written);
            ++directLogCount;
        }

        uint32_t unwritten;
        err = OS::writeBlock(m_file, s, len, unwritten);
        m_written += len - unwritten;
        return err;
    }

    // Not many bytes, so copy into buffer.
    memcpy(m_bytes + m_col, s, len);
    m_col += (uint8_t)len;
    m_written += len;

    return nullptr;
}

MyError OutputBuffer::num(int8_t value)
{
    return num(int32_t(value));
}

MyError OutputBuffer::num(uint8_t value)
{
    return num(uint32_t(value));
}

// `output_number`
MyError OutputBuffer::num(int32_t value)
{
    char out[12]; // "-2147483648\0"
    uint32_t len;

    MyError err = OS::binaryToDecimal(value, out, sizeof(out), len);
    if (err)
        return err;

    return str(out, len);
}

MyError OutputBuffer::num(uint32_t value)
{
    char out[12]; // "4294967295\0"
    uint32_t len = sizeof(out);

    MyError err = OS::convertCardinal4(value, out, len);
    if (err)
        return err;

    return str(out);
}

MyError OutputBuffer::num(OS::Millipoint v)
{
    return num(v.raw());
}

MyError OutputBuffer::num(Draw::Unit value)
{
    return num(value.raw());
}

// `output_hexbyte`
MyError OutputBuffer::hex(uint8_t value)
{
    static const char hexdigits[] = "0123456789abcdef";
    char buf[2];

    buf[0] = hexdigits[(value >> 4) & 0xF];
    buf[1] = hexdigits[value & 0xF];

    return str(buf, 2);
}

// `output_numberspace`
MyError OutputBuffer::numSpace(int32_t v)
{
    MyError err = num(v);
    if (err)
        return err;

    return bput(' ');
}

MyError OutputBuffer::numSpace(OS::Unit v)
{
    return numSpace(v.raw());
}

MyError OutputBuffer::numSpace(OS::Millipoint v)
{
    return numSpace(v.raw());
}

MyError OutputBuffer::numSpace(Draw::Unit value)
{
    MyError err = num(value);
    if (err)
        return err;

    return bput(' ');
}

// `output_string` - Stop at the first byte outside the inclusive range.
MyError OutputBuffer::str(const char* s, uint8_t min, uint8_t max)
{
    MyError err;
    const uint8_t range = max - min;
    while (*s) {
        char c = *s++;
        if (uint8_t(c) - min > range)
            return nullptr;

        if ((err = bput(c)) != nullptr)
            return err;
    }

    return nullptr;
}

// `output_stringN` - Scan a fixed number of bytes, outputting those in range.
MyError OutputBuffer::strN(const char* s, uint32_t len, uint8_t min, uint8_t max)
{
    MyError err;
    const uint8_t range = max - min;

    for (int32_t i = 0; i < len; ++i) {
        char c = s[i];

        if (uint8_t(c) - min > range)
            continue;

        if ((err = byte(c)) != nullptr)
            return err;
    }

    return nullptr;
}

// `output_variable`
#if 0
MyError OutputBuffer::write(const char* s)
{
    // Needs expansion buffer... CoreWS::instance() or passed in?
}
#endif

// `output_character`
// `bput`
MyError OutputBuffer::bput(uint8_t b)
{
    append(b);

    if (b != '\n' && col() < OUTPUT_BUFFER_SIZE)
        return nullptr;

    return flush();
}

MyError OutputBuffer::writeReal(int32_t numerator, int32_t denominator)
{
    if (denominator == 0)
        return num(numerator);

    const int32_t decimalPlaces = 8;
    const int64_t decimalScale = 100000000;

    int64_t n = numerator;
    int64_t d = denominator;
    bool negative = false;

    if (n < 0) {
        n = -n;
        negative = !negative;
    }
    if (d < 0) {
        d = -d;
        negative = !negative;
    }

    int64_t integer = n / d;
    int64_t rem = n % d;
    int64_t frac = ((rem * decimalScale) + (d / 2)) / d;

    if (frac == decimalScale) {
        ++integer;
        frac = 0;
    }

    MyError err = nullptr;
    if (negative) {
        if ((err = str('-')) != nullptr)
            return err;
    }

    if ((err = num((int32_t)integer)) != nullptr)
        return err;

    if (frac == 0)
        return nullptr;

    char buf[decimalPlaces + 2];
    buf[0] = '.';
    for (int i = decimalPlaces; i >= 1; --i) {
        buf[i] = char('0' + (frac % 10));
        frac /= 10;
    }
    buf[decimalPlaces + 1] = '\0';

    int end = decimalPlaces;
    while (end > 1 && buf[end] == '0') {
        buf[end] = '\0';
        --end;
    }

    return str(buf);
}
