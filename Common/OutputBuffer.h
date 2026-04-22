#ifndef COMMON_OUTPUTBUFFER_H
#define COMMON_OUTPUTBUFFER_H

#include "RLib/RLib.h"
#include "RLib/Draw.h"
#include "RLibX/OS.h"

// Shared buffer for ASCII85 output and BPUT.
class OutputBuffer
{
public:
    OutputBuffer(FileHandle file) : m_file(file) { }

    MyError write(const char* s);   // `output_immstring`
    MyError write(const char* s, size_t len);
    MyError write(char c);          // `output_character`
    MyError write(uint8_t c) { return write(char(c)); }
    MyError write(int32_t v);       // `output_number`
    MyError write(uint32_t v);
    MyError write(OS::Millipoint v);
    MyError write(Draw::Unit v);

    // Output a byte as a two digit hexadecimal number.
    MyError writeHexByte(uint8_t value);

    MyError writeSpace(int32_t v);  // `output_numberspace`
    MyError writeSpace(OS::Unit v);
    MyError writeSpace(OS::Millipoint v);
    MyError writeSpace(Draw::Unit v);

    // Output 's', terminated by a character not between min/max (inclusive).
    MyError writeString(const char *s, uint8_t min, uint8_t max); // `output_string`

//    MyError writeVariable(const char* v); // `output_variable`

    MyError flush();
    static void reset() { s_col = 0; }
    static uint8_t col() { return s_col; }
    static void append(char c) { s_bytes[s_col++] = c; }

protected:
    FileHandle file() const { return m_file; }
    static char* bytes() { return s_bytes; }

private:
    MyError bput(char c);   //`bput`

private:
    static char         s_bytes[93];
    static uint8_t      s_col;

    const FileHandle    m_file;
};

#endif
