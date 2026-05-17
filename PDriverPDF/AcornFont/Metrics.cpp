#include "Core/PDriver.h"

#include "Metrics.h"

#include "FileReader.h"

namespace AcornFont {

Metrics::Metrics()
    : m_map(nullptr)
    , m_widths(nullptr)
    , m_mapSize(0)
    , m_charCount(0)
{
}

Metrics::~Metrics()
{
    clear();
}

bool Metrics::load(const char* path)
{
    clear();

    FileReader file;
    if (!file.open(path))
        return false;

    if (file.length() < sizeof(Metrics::Header))
        return false;

    Header header;
    if (!file.readAt(0, &header, sizeof(header)))
        return false;

    if (header.xScale != 16 || header.yScale != 16)
        return false;

    if (header.version != 0 && header.version != 2)
        return false;

    uint32_t charCount = header.charCountLow +
                         (uint32_t(header.charCountHigh) * 256);
    uint32_t mapOffset = sizeof(Header);
    uint32_t mapSize = 256;

    if ((header.flags & (1u << 5)) != 0) {
        uint16_t mapSizeFromFile;
        if (!file.readAt(mapOffset, &mapSizeFromFile, sizeof(mapSizeFromFile)))
            return false;

        mapSize = mapSizeFromFile;
        mapOffset += sizeof(uint16_t);
    }

    if (mapOffset > file.length() || mapSize > file.length() - mapOffset)
        return false;

    uint8_t* map = nullptr;
    if (mapSize != 0) {
        map = new uint8_t[mapSize];
        if (map == nullptr)
            return false;

        if (!file.readAt(mapOffset, map, mapSize)) {
            delete[] map;
            return false;
        }
    }

    int16_t* widths = nullptr;
    if ((header.flags & (1u << 1)) == 0) {
        uint32_t widthsOffset = mapOffset + mapSize;
        if ((header.flags & 1u) == 0) {
            if (charCount > 0xffffffffu / 8) {
                delete[] map;
                return false;
            }
            widthsOffset += charCount * 8;
        }

        if (charCount > 0xffffffffu / sizeof(int16_t)) {
            delete[] map;
            return false;
        }

        uint32_t widthsBytes = charCount * sizeof(int16_t);
        if (widthsOffset > file.length() ||
            widthsBytes > file.length() - widthsOffset) {
            delete[] map;
            return false;
        }

        if (charCount != 0) {
            widths = new int16_t[charCount];
            if (widths == nullptr) {
                delete[] map;
                return false;
            }

            if (!file.readAt(widthsOffset, widths, widthsBytes)) {
                delete[] map;
                delete[] widths;
                return false;
            }
        }
    }

    m_map = map;
    m_widths = widths;
    m_mapSize = mapSize;
    m_charCount = charCount;

    return true;
}

void Metrics::clear()
{
    delete[] m_map;
    delete[] m_widths;

    m_map = nullptr;
    m_widths = nullptr;
    m_mapSize = 0;
    m_charCount = 0;
}

void Metrics::swap(Metrics& other)
{
    uint8_t* map = m_map;
    int16_t* widths = m_widths;
    uint32_t mapSize = m_mapSize;
    uint32_t charCount = m_charCount;

    m_map = other.m_map;
    m_widths = other.m_widths;
    m_mapSize = other.m_mapSize;
    m_charCount = other.m_charCount;

    other.m_map = map;
    other.m_widths = widths;
    other.m_mapSize = mapSize;
    other.m_charCount = charCount;
}

int32_t Metrics::widthForCode(uint32_t sourceCode) const
{
    if (m_widths == nullptr)
        return 0;

    uint32_t index = sourceCode;
    if (m_mapSize != 0) {
        if (sourceCode >= m_mapSize)
            return 0;
        index = m_map[sourceCode];
    }

    if (index >= m_charCount)
        return 0;

    return m_widths[index];
}

} // namespace AcornFont
