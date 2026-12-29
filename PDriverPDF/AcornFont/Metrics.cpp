#include "Core/PDriver.h"

#include "Metrics.h"

#include "FileReader.h"

#include <string.h>

namespace AcornFont {

static const uint8_t MetricsFlag_NoBBoxes = 1u << 0;
static const uint8_t MetricsFlag_NoXOffsets = 1u << 1;
static const uint8_t MetricsFlag_NoYOffsets = 1u << 2;
static const uint8_t MetricsFlag_MoreData = 1u << 3;
static const uint8_t MetricsFlag_MapSized = 1u << 5;
static const uint8_t MetricsFlag_Prescaled = 1u << 7;
static const uint8_t MetricsFlag_Reserved = 1u << 4;

static bool hasRange(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

static uint16_t readU16(const uint8_t* ptr)
{
    return uint16_t(ptr[0] | (uint16_t(ptr[1]) << 8));
}

static int16_t readI16(const uint8_t* ptr)
{
    return (int16_t)readU16(ptr);
}

static bool checkedAdd(uint32_t value, uint32_t add, uint32_t& result)
{
    if (add > 0xffffffffu - value)
        return false;

    result = value + add;
    return true;
}

static bool checkedTableSize(uint32_t charCount, uint32_t itemSize, uint32_t& size)
{
    if (itemSize != 0 && charCount > 0xffffffffu / itemSize)
        return false;

    size = charCount * itemSize;
    return true;
}

Metrics::Metrics()
    : m_map(nullptr)
    , m_widths(nullptr)
    , m_defaultWidth(0)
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

    uint8_t* data = nullptr;
    uint32_t length = 0;
    if (!file.readAll(data, length))
        return false;

    if (length < sizeof(Metrics::Header)) {
        delete[] data;
        return false;
    }

    Header header;
    memcpy(&header, data, sizeof(header));

    /* The Font Manager rejects version 1, and version 0 cannot carry flags or
       a high byte for the character count. Prescaled metrics are stored as
       words, not design-unit halfwords, so they are not useful for embedding. */
    if (header.xScale != 16 || header.yScale != 16 ||
        header.version == 1 ||
        header.version > 2 ||
        (header.flags & (MetricsFlag_Reserved | MetricsFlag_Prescaled)) != 0 ||
        (header.version == 0 &&
         (header.flags != 0 || header.charCountHigh != 0))) {
        delete[] data;
        return false;
    }

    uint32_t charCount = header.charCountLow +
                         (uint32_t(header.charCountHigh) * 256);
    uint32_t pos = sizeof(Header);
    uint32_t mapSize = 256;

    if ((header.flags & MetricsFlag_MapSized) != 0) {
        if (!hasRange(length, pos, sizeof(uint16_t))) {
            delete[] data;
            return false;
        }

        mapSize = readU16(data + pos);
        pos += sizeof(uint16_t);
    }

    if (!hasRange(length, pos, mapSize)) {
        delete[] data;
        return false;
    }

    uint8_t* map = nullptr;
    if (mapSize != 0) {
        map = new uint8_t[mapSize];
        if (map == nullptr) {
            delete[] data;
            return false;
        }

        memcpy(map, data + pos, mapSize);
    }
    pos += mapSize;

    uint32_t bboxBytes = 0;
    uint32_t metricBytes = 0;
    if (!checkedTableSize(charCount, 8, bboxBytes) ||
        !checkedTableSize(charCount, sizeof(int16_t), metricBytes)) {
        delete[] data;
        delete[] map;
        return false;
    }

    if ((header.flags & MetricsFlag_NoBBoxes) == 0 &&
        !checkedAdd(pos, bboxBytes, pos)) {
        delete[] data;
        delete[] map;
        return false;
    }

    if (!hasRange(length, pos, 0)) {
        delete[] data;
        delete[] map;
        return false;
    }

    int16_t* widths = nullptr;
    if ((header.flags & MetricsFlag_NoXOffsets) == 0) {
        if (!hasRange(length, pos, metricBytes)) {
            delete[] data;
            delete[] map;
            return false;
        }

        if (charCount != 0) {
            widths = new int16_t[charCount];
            if (widths == nullptr) {
                delete[] data;
                delete[] map;
                return false;
            }

            memcpy(widths, data + pos, metricBytes);
        }

        pos += metricBytes;
    }

    if ((header.flags & MetricsFlag_NoYOffsets) == 0 &&
        !checkedAdd(pos, metricBytes, pos)) {
        delete[] data;
        delete[] map;
        delete[] widths;
        return false;
    }

    int32_t defaultWidth = 0;
    if ((header.flags & MetricsFlag_MoreData) != 0) {
        if (!hasRange(length, pos, 4)) {
            delete[] data;
            delete[] map;
            delete[] widths;
            return false;
        }

        uint32_t miscOffset = 0;
        if (!checkedAdd(pos, readU16(data + pos), miscOffset)) {
            delete[] data;
            delete[] map;
            delete[] widths;
            return false;
        }

        /* Area 0 starts with the font bbox, then default x/y offsets. */
        if (!hasRange(length, miscOffset, 12)) {
            delete[] data;
            delete[] map;
            delete[] widths;
            return false;
        }

        if ((header.flags & MetricsFlag_NoXOffsets) != 0)
            defaultWidth = readI16(data + miscOffset + 8);
    }

    delete[] data;

    m_map = map;
    m_widths = widths;
    m_defaultWidth = defaultWidth;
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
    m_defaultWidth = 0;
    m_mapSize = 0;
    m_charCount = 0;
}

void Metrics::swap(Metrics& other)
{
    uint8_t* map = m_map;
    int16_t* widths = m_widths;
    int32_t defaultWidth = m_defaultWidth;
    uint32_t mapSize = m_mapSize;
    uint32_t charCount = m_charCount;

    m_map = other.m_map;
    m_widths = other.m_widths;
    m_defaultWidth = other.m_defaultWidth;
    m_mapSize = other.m_mapSize;
    m_charCount = other.m_charCount;

    other.m_map = map;
    other.m_widths = widths;
    other.m_defaultWidth = defaultWidth;
    other.m_mapSize = mapSize;
    other.m_charCount = charCount;
}

int32_t Metrics::widthForCode(uint32_t sourceCode) const
{
    // Fixed-width fonts can omit both the map and the per-character table.
    if (m_widths == nullptr)
        return m_defaultWidth;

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
