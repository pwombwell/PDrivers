#include "OutputBuffer.h"

#include "Core/OS.h"

#include "RLib/OS/Convert.h"
#include "RLibX/OSGBPB.h"

char    OutputBuffer::s_bytes[93];
uint8_t OutputBuffer::s_col;

MyError OutputBuffer::flush()
{
    if (s_col == 0)
        return nullptr;

    uint8_t count = s_col;
    s_col = 0;
 
    uint32_t unwritten;
    return OSGBPB::xwrite(m_file, s_bytes, count, unwritten);
}

// `output_immstring`
MyError OutputBuffer::write(const char* s)
{
    MyError err = nullptr;

    while (*s && !err)
        err = bput(*s++);

    return err;
}

MyError OutputBuffer::write(const char* s, size_t len)
{
    MyError err = nullptr;
    const char* end = s + len;

    while (s < end && !err)
        err = bput(*s++);

    return err;
}

// `output_character`
MyError OutputBuffer::write(char c)
{
    return bput(c);
}

// `output_number`
MyError OutputBuffer::write(int32_t value)
{
    char out[12]; // "-2147483648\0"
    uint32_t len = sizeof(out);

    MyError err = OS::binaryToDecimal(value, out, &len);
    if (err)
        return err;

    return write(out, len);
}

MyError OutputBuffer::write(uint32_t value)
{
    char out[12]; // "4294967295\0"
    uint32_t len = sizeof(out);

    MyError err = OS::convertCardinal4(value, out, len);
    if (err)
        return err;

    return write(out);
}

MyError OutputBuffer::write(OS::Millipoint v)
{
    return write(v.raw());
}

MyError OutputBuffer::write(Draw::Unit value)
{
    int32_t v = value.raw();
    int sign = 0;
    if (v < 0) {
        sign = 1;
        v = -v;
    }

    int32_t integer = v / 256;
    int32_t rem = v % 256;

    int32_t frac = 0;
    if (rem != 0) {
        frac = (rem * 10000 + (256 / 2)) / 256;
        if (frac == 10000) {
            frac = 0;
            integer += 1;
        }
    }

    MyError err = nullptr;
    if (sign) {
        err = write('-');
        if (err) {
            return err;
        }
    }

    if ((err = write(int32_t(integer))) != nullptr)
        return err;

    if (frac != 0) {
        char buf[6];
        buf[0] = '.';
        buf[1] = (char)('0' + (frac / 1000) % 10);
        buf[2] = (char)('0' + (frac / 100) % 10);
        buf[3] = (char)('0' + (frac / 10) % 10);
        buf[4] = (char)('0' + (frac % 10));
        buf[5] = '\0';

        int end = 4;
        while (end > 1 && buf[end] == '0') {
            buf[end] = '\0';
            --end;
        }

        if ((err = write(buf)) != nullptr)
            return err;
    }

    return nullptr;
}

// `output_hexbyte`
MyError OutputBuffer::writeHexByte(uint8_t value)
{
    static const char hexdigits[] = "0123456789ABCDEF";
    MyError err = write(hexdigits[(value >> 4) & 0xF]);
    if (err) {
        return err;
    }
    return write(hexdigits[value & 0xF]);
}

// `output_numberspace`
MyError OutputBuffer::writeSpace(int32_t v)
{
    MyError err = write(v);
    if (err)
        return err;

    return bput(' ');
}

MyError OutputBuffer::writeSpace(OS::Unit v)
{
    return writeSpace(v.raw());
}

MyError OutputBuffer::writeSpace(OS::Millipoint v)
{
    return writeSpace(v.raw());
}

MyError OutputBuffer::writeSpace(Draw::Unit value)
{
    MyError err = write(value);
    if (err)
        return err;

    return bput(' ');
}

// `output_string`
MyError OutputBuffer::writeString(const char* s, uint8_t min, uint8_t max)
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

// `output_variable`
#if 0
MyError OutputBuffer::write(const char* s)
{
    // Needs expansion buffer... CoreWS::instance() or passed in?
}
#endif
MyError OutputBuffer::bput(char c)
{
    append(c);

    if (c != '\n' && col() < 90) {
        return nullptr;
    }

    return flush();
}
