#ifndef COMMON_ASCII85_H
#define COMMON_ASCII85_H

#include "Core/PDriver.h"

class JobWS;

// Shared buffer for ASCII85 output and BPUT.
class SharedOutputBuffer
{
public:
    SharedOutputBuffer() : m_col(0) { }

    _kernel_oserror* flush(FileHandle file);

    uint8_t col() const { return m_col; }
    void reset() { m_col = 0; }

    char* bytes() { return m_bytes; }
    const char* bytes() const { return m_bytes; }

    void append(char c) { m_bytes[m_col++] = c; }

private:
    char    m_bytes[93];
    uint8_t m_col;
};

class Ascii85
{
public:
    Ascii85(JobWS& jobWS);

    // Flushes any pending BPUT data from the shared buffer.
    _kernel_oserror* begin();

    // Output a block of data as PostScript ASCII85 encoded data.
    _kernel_oserror* output(const uint8_t* data, uint32_t length);

    // Output a single byte as PostScript ASCII85 encoded data.  
    _kernel_oserror* output(uint8_t c);

    // Flush and output end of data for ASCII85.
    _kernel_oserror* end();

private:
    _kernel_oserror* encode(uint32_t value, uint32_t count);

    SharedOutputBuffer& m_buffer;
    const FileHandle    m_file;

    // ASCII85 encodes four bytes at a time. They are stored in m_pendingBytes.
    // m_numPendingBytes stores how many bytes are pending.
    uint32_t            m_pendingBytes;
    uint8_t             m_numPendingBytes;
};

#endif
