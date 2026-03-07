#ifndef COMMON_ASCII85_H
#define COMMON_ASCII85_H

#include "Core/PDriver.h"

struct BPutBuffer
{
    char m_bytes[93];
};

struct Ascii85LineBuffer
{
    uint8_t m_bytes[93];
};

class Ascii85
{
public:
    Ascii85(Ascii85LineBuffer& lineBuffer, FileHandle file);

    // Output a block of data as PostScript ASCII85 encoded data.
    _kernel_oserror* output(const uint8_t* data,
                            uint32_t length);

    // Output a single byte as PostScript ASCII85 encoded data.  
    _kernel_oserror* output(uint8_t c);

    // Flush and output end of data for ASCII85.
    _kernel_oserror* end();

private:
    _kernel_oserror* encode(uint8_t* buffer,
                            uint32_t* columns,
                            uint32_t value,
                            uint32_t count);

    Ascii85LineBuffer&  m_lineBuffer;
    FileHandle          m_file;

    uint32_t            m_pending;
    uint8_t             m_n_pending;
    uint8_t             m_n_columns;
};

#endif
