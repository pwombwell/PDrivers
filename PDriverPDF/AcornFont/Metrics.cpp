#include "Core/PDriver.h"

#include "Metrics.h"

#include <stdio.h>
#include <string.h>

namespace AcornFont {

Metrics::Metrics()
    : m_buffer()
    , m_mapOffset(0)
    , m_mapSize(0)
    , m_widthsOffset(0)
    , m_charCount(0)
{
}

bool Metrics::load(FileBuffer& buffer)
{
    if (buffer.length() < sizeof(Metrics::Header))
        return false;

    const Header* header =
        (const Header*)buffer.data();
    if (header->xScale.get() != 16 || header->yScale.get() != 16)
        return false;

    if (header->version != 0 && header->version != 2)
        return false;

    uint32_t charCount = header->charCountLow +
                         (uint32_t(header->charCountHigh) * 256);
    uint32_t mapOffset = sizeof(Header);
    uint32_t mapSize = 256;

    if ((header->flags & (1u << 5)) != 0) {
        if (mapOffset + sizeof(FileU16) > buffer.length())
            return false;
        mapSize = ((const FileU16*)(buffer.data() + mapOffset))->get();
        mapOffset += sizeof(FileU16);
    }

    if (mapOffset + mapSize > buffer.length())
        return false;

    uint32_t widthsOffset = 0;
    if ((header->flags & (1u << 1)) == 0) {
        widthsOffset = mapOffset + mapSize;
        if ((header->flags & 1u) == 0)
            widthsOffset += charCount * 8;
        if (widthsOffset + (charCount * sizeof(FileS16)) > buffer.length())
            return false;
    }

    m_buffer.swap(buffer);
    m_mapOffset = mapOffset;
    m_mapSize = mapSize;
    m_widthsOffset = widthsOffset;
    m_charCount = charCount;

    return true;
}

void Metrics::swap(Metrics& other)
{
    m_buffer.swap(other.m_buffer);

    uint32_t mapOffset = m_mapOffset;
    uint32_t mapSize = m_mapSize;
    uint32_t widthsOffset = m_widthsOffset;
    uint32_t charCount = m_charCount;

    m_mapOffset = other.m_mapOffset;
    m_mapSize = other.m_mapSize;
    m_widthsOffset = other.m_widthsOffset;
    m_charCount = other.m_charCount;

    other.m_mapOffset = mapOffset;
    other.m_mapSize = mapSize;
    other.m_widthsOffset = widthsOffset;
    other.m_charCount = charCount;
}

int32_t Metrics::widthForCode(uint32_t sourceCode) const
{
    if (m_widthsOffset == 0)
        return 0;

    uint32_t index = sourceCode;
    if (m_mapSize != 0) {
        if (sourceCode >= m_mapSize)
            return 0;
        index = m_buffer.data()[m_mapOffset + sourceCode];
    }

    if (index >= m_charCount)
        return 0;

    const FileS16* widths = (const FileS16*)(m_buffer.data() + m_widthsOffset);
    return widths[index].get();
}

} // namespace AcornFont
