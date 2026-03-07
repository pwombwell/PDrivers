#include "Core/PDriver.h"

#include "Ascii85.h"

#include "RLib/OSGBPB.h"

static const uint32_t Ascii85Pow4 = 85u * 85u * 85u * 85u;
static const uint32_t Ascii85Pow3 = 85u * 85u * 85u;
static const uint32_t Ascii85Pow2 = 85u * 85u;

Ascii85::Ascii85(Ascii85LineBuffer& lineBuffer, FileHandle file)
    : m_lineBuffer(lineBuffer)
    , m_file(file)
{
    m_pending = 0;
    m_n_pending = 0;
    m_n_columns = 0;
}

_kernel_oserror* Ascii85::encode(uint8_t* buffer,
                                 uint32_t* columns,
                                 uint32_t value,
                                 uint32_t count)
{
    if (value == 0 && count == 4) {
        buffer[(*columns)++] = 'z';
    } else {
        uint32_t v = value;
        uint32_t digits[5];
        digits[0] = v / Ascii85Pow4;
        v %= Ascii85Pow4;
        digits[1] = v / Ascii85Pow3;
        v %= Ascii85Pow3;
        digits[2] = v / Ascii85Pow2;
        v %= Ascii85Pow2;
        digits[3] = v / 85u;
        digits[4] = v % 85u;

        for (uint32_t i = 0; i < count + 1; ++i) {
            buffer[(*columns)++] = (uint8_t)('!' + digits[i]);
        }
    }

    if (*columns >= 80) {
        buffer[(*columns)++] = '\n';

        uint32_t unwritten;
        _kernel_oserror* err = OSGBPB::xwrite(m_file, buffer, (int)*columns, unwritten);

        *columns = 0;

        if (err)
            return err;
    }

    return nullptr;
}

_kernel_oserror* Ascii85::output(const uint8_t* data, uint32_t length)
{
    uint32_t pending = m_pending;
    uint32_t nPending = m_n_pending;
    uint32_t columns = m_n_columns;
    const uint32_t origPending = pending;
    uint8_t* buffer = m_lineBuffer.m_bytes;

    for (uint32_t i = 0; i < length; ++i) {
        pending = (pending << 8) | data[i];
        nPending += 1;
        if (nPending == 4) {
            _kernel_oserror* err = encode(buffer, &columns, pending, 4);
            pending = 0;
            nPending = 0;
            if (err) {
                m_n_columns = (uint8_t)columns;
                m_n_pending = (uint8_t)nPending;
                m_pending = origPending;
                return err;
            }
        }
    }

    m_pending = pending;
    m_n_pending = (uint8_t)nPending;
    m_n_columns = (uint8_t)columns;
    return nullptr;
}

_kernel_oserror* Ascii85::output(uint8_t value)
{
    const uint32_t origPending = m_pending;
    const uint32_t origNPending = m_n_pending;
    uint32_t pending = origPending;
    uint32_t nPending = origNPending;
    uint32_t columns = m_n_columns;
    uint8_t* buffer = m_lineBuffer.m_bytes;

    pending = (pending << 8) | value;
    nPending += 1;

    if (nPending == 4) {
        _kernel_oserror* err = encode(buffer, &columns, pending, 4);
        m_n_columns = (uint8_t)columns;
        if (err) {
            m_pending = origPending;
            m_n_pending = (uint8_t)origNPending;
            return err;
        }
        pending = 0;
        nPending = 0;
    }

    m_pending = pending;
    m_n_pending = (uint8_t)nPending;
    m_n_columns = (uint8_t)columns;
    return nullptr;
}

_kernel_oserror* Ascii85::end()
{
    uint32_t pending = m_pending;
    uint32_t nPending = m_n_pending;
    uint32_t columns = m_n_columns;
    uint8_t* buffer = m_lineBuffer.m_bytes;
    _kernel_oserror* err;

    if (nPending != 0) {
        if (nPending < 4) {
            uint32_t shift = (4 - nPending) * 8;
            pending <<= shift;
        }
        err = encode(buffer, &columns, pending, nPending);
        if (err)
            return err;
    }

    buffer[columns++] = '~';
    buffer[columns++] = '>';
    buffer[columns++] = '\n';

    uint32_t unwritten;
    err = OSGBPB::xwrite(m_file, buffer, (int)columns, unwritten);
    if (err)
        return err;

    m_n_columns = 0;
    m_n_pending = 0;
    m_pending = 0;

    return nullptr;
}
