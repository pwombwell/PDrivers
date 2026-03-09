#include "Core/PDriver.h"

#include "Ascii85.h"
#include "JobWS.h"

#include "RLib/OSGBPB.h"

// SharedOutputBuffer -------------
_kernel_oserror* SharedOutputBuffer::flush(FileHandle file)
{
    if (m_col == 0)
        return nullptr;

    uint8_t count = m_col;
    m_col = 0;
 
    uint32_t unwritten;
    return OSGBPB::xwrite(file, m_bytes, count, unwritten);
}

// ASCII85 ------------------------

static const uint32_t Ascii85Pow4 = 85u * 85u * 85u * 85u;
static const uint32_t Ascii85Pow3 = 85u * 85u * 85u;
static const uint32_t Ascii85Pow2 = 85u * 85u;

Ascii85::Ascii85(JobWS& jobWS)
    : m_buffer(jobWS.sharedOutput())
    , m_file(jobWS.jobhandle)
{
    m_pendingBytes = 0;
    m_numPendingBytes = 0;
}

_kernel_oserror* Ascii85::begin()
{
    m_pendingBytes = 0;
    m_numPendingBytes = 0;
    return m_buffer.flush(m_file);
}

_kernel_oserror* Ascii85::encode(uint32_t value, uint32_t count)
{
    char* buffer = m_buffer.bytes();

    if (value == 0 && count == 4) {
        m_buffer.append('z');
    } else {
        uint32_t v = value;

        m_buffer.append('!' + uint8_t(v / Ascii85Pow4));
        v %= Ascii85Pow4;

        if (count >= 1) {
            m_buffer.append('!' + uint8_t(v / Ascii85Pow3));
            v %= Ascii85Pow3;
        }
        if (count >= 2) {
            m_buffer.append('!' + uint8_t(v / Ascii85Pow2));
            v %= Ascii85Pow2;
        }
        if (count >= 3) {
            m_buffer.append('!' + uint8_t(v / 85));
            v %= 85;
        }
        if (count >= 4) {
            m_buffer.append('!' + uint8_t(v));
        }
    }

    if (m_buffer.col() < 80)
        return nullptr;

    // Wrap around 80-cols.
    m_buffer.append('\n');

    uint8_t col = m_buffer.col();
    m_buffer.reset();

    uint32_t unwritten;
    return OSGBPB::xwrite(m_file, buffer, col, unwritten);
}

_kernel_oserror* Ascii85::output(const uint8_t* data, uint32_t length)
{
    _kernel_oserror* err;

    for (uint32_t i = 0; i < length; ++i) {
        m_pendingBytes = (m_pendingBytes << 8) | data[i];
        m_numPendingBytes++;
        
        if (m_numPendingBytes == 4) {
            if ((err = encode(m_pendingBytes, 4)) != nullptr)
                return err;

            m_pendingBytes = 0;
            m_numPendingBytes = 0;
        }
    }

    return nullptr;
}

_kernel_oserror* Ascii85::output(uint8_t value)
{
    _kernel_oserror* err;

    m_pendingBytes = (m_pendingBytes << 8) | value;
    m_numPendingBytes++;

    if (m_numPendingBytes == 4) {
        if ((err = encode(m_pendingBytes, 4)) != nullptr)
            return err;

        m_pendingBytes = 0;
        m_numPendingBytes = 0;
    }

    return nullptr;
}

_kernel_oserror* Ascii85::end()
{
    _kernel_oserror* err;

    if (m_numPendingBytes != 0) {
        if (m_numPendingBytes < 4)
            m_pendingBytes <<= (4 - m_numPendingBytes) * 8;

        if ((err = encode(m_pendingBytes, m_numPendingBytes)) != nullptr)
            return err;
    }

    m_buffer.append('~');
    m_buffer.append('>');
    m_buffer.append('\n');

    m_numPendingBytes = 0;
    m_pendingBytes = 0;
    uint8_t col = m_buffer.col();
    m_buffer.reset();

    uint32_t unwritten;
    return OSGBPB::xwrite(m_file, m_buffer.bytes(), col, unwritten);
}
