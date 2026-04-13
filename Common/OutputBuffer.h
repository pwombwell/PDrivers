#ifndef COMMON_OUTPUTBUFFER_H
#define COMMON_OUTPUTBUFFER_H

#include "RLib/RLib.h"

class CoreWS;

// Shared buffer for ASCII85 output and BPUT.
class OutputBuffer
{
public:
    OutputBuffer(CoreWS& ws);
    OutputBuffer(FileHandle file) : m_file(file) { }

    MyError flush();

    static uint8_t col() { return s_col; }
    static void reset() { s_col = 0; }

    static char* bytes() { return s_bytes; }

    static void append(char c) { s_bytes[s_col++] = c; }

private:
    static char         s_bytes[93];
    static uint8_t      s_col;

    const FileHandle    m_file;
};

#endif
