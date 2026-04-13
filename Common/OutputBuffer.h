#ifndef COMMON_OUTPUTBUFFER_H
#define COMMON_OUTPUTBUFFER_H

#include "RLib/RLib.h"

// Shared buffer for ASCII85 output and BPUT.
class OutputBuffer
{
public:
    OutputBuffer(FileHandle file) : m_file(file) { }

    MyError write(const char *s);   // `output_immstring`
    MyError write(char c);          // `output_character`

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
