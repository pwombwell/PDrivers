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

class SharedOutputState
{
public:
    SharedOutputState()
        : m_nBuffered(0)
    {
    }

    void reset() { m_nBuffered = 0; }

    uint8_t bufferedCount() const { return m_nBuffered; }
    void setBufferedCount(uint8_t nBuffered) { m_nBuffered = nBuffered; }

    BPutBuffer& bputBuffer() { return m_buffers.m_bputBuffer; }
    const BPutBuffer& bputBuffer() const { return m_buffers.m_bputBuffer; }

    Ascii85LineBuffer& ascii85LineBuffer() { return m_buffers.m_ascii85LineBuffer; }
    const Ascii85LineBuffer& ascii85LineBuffer() const { return m_buffers.m_ascii85LineBuffer; }

private:
    union Buffers
    {
        BPutBuffer        m_bputBuffer;
        Ascii85LineBuffer m_ascii85LineBuffer;
    } m_buffers;

    uint8_t m_nBuffered;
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
