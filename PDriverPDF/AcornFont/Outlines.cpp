#include "Core/PDriver.h"

#include "Outlines.h"

#include "FileReader.h"

#include <string.h>

namespace AcornFont {

static uint32_t readU32(const uint8_t* ptr)
{
    uint32_t value;
    memcpy(&value, ptr, sizeof(value));
    return value;
}

static bool readGlyphPoint(const uint8_t*& ptr,
                           const uint8_t* end,
                           bool twelveBitCoords,
                           Outlines::GlyphPoint& point)
{
    if (ptr == nullptr || end == nullptr || ptr > end)
        return false;

    if (twelveBitCoords) {
        if (end - ptr < 3)
            return false;

        uint32_t b0 = ptr[0];
        uint32_t b1 = ptr[1];
        uint32_t b2 = ptr[2];
        point.x = int32_t((b0 << 20) | (b1 << 28)) >> 20;
        point.y = int32_t((b1 << 16) | (b2 << 24)) >> 20;
        ptr += 3;
        return true;
    }

    if (end - ptr < 2)
        return false;

    point.x = int8_t(*ptr++);
    point.y = int8_t(*ptr++);
    return true;
}

Outlines::Outlines()
    : m_glyphs(nullptr)
    , m_glyphCount(0)
    , m_glyphData(nullptr)
    , m_glyphDataLength(0)
    , m_glyphDataCapacity(0)
    , m_version(0)
    , m_designSize(0)
    , m_chunkCount(0)
{
}

bool Outlines::load(const char* path)
{
    clear();

    FileReader file;
    if (!file.open(path))
        return false;

    if (file.length() < sizeof(Outlines::Header))
        return false;

    Header header;
    if (!file.readAt(0, &header, sizeof(header)) ||
        memcmp(header.tag, "FONT", 4) != 0)
        return false;

    int32_t designSize = header.designSize;
    if (designSize <= 0)
        return false;

    uint32_t chunkIndexOffset;
    uint32_t chunkCount;
    if (header.version < 8) {
        chunkIndexOffset = sizeof(Outlines::Header);
        chunkCount = 8;
    } else {
        if (file.length() < sizeof(Header) + sizeof(HeaderV8))
            return false;

        HeaderV8 headerV8;
        if (!file.readAt(sizeof(Header), &headerV8, sizeof(headerV8)))
            return false;

        chunkIndexOffset = headerV8.chunkIndexOffset;
        chunkCount = headerV8.chunkCount;
    }

    if (chunkCount > 0xffffffffu / 32)
        return false;

    uint32_t indexBytes = (chunkCount + 1) * sizeof(uint32_t);
    if (chunkCount == 0 ||
        chunkIndexOffset > file.length() ||
        indexBytes > file.length() - chunkIndexOffset)
        return false;

    uint32_t* chunkIndex = new uint32_t[chunkCount + 1];
    if (chunkIndex == nullptr)
        return false;

    if (!file.readAt(chunkIndexOffset, chunkIndex, indexBytes)) {
        delete[] chunkIndex;
        return false;
    }

    uint32_t glyphCount = chunkCount * 32;
    GlyphEntry* glyphs = new GlyphEntry[glyphCount];
    if (glyphs == nullptr) {
        delete[] chunkIndex;
        return false;
    }

    m_glyphs = glyphs;
    m_glyphCount = glyphCount;
    m_version = header.version;
    m_designSize = designSize;
    m_chunkCount = chunkCount;

    for (uint32_t chunkNo = 0; chunkNo < chunkCount; ++chunkNo) {
        uint32_t chunkStart = chunkIndex[chunkNo];
        uint32_t chunkEnd = chunkIndex[chunkNo + 1];
        if (chunkStart >= chunkEnd || chunkEnd > file.length())
            continue;

        uint32_t chunkLength = chunkEnd - chunkStart;
        uint8_t* chunk = new uint8_t[chunkLength];
        if (chunk == nullptr) {
            delete[] chunkIndex;
            clear();
            return false;
        }

        if (!file.readAt(chunkStart, chunk, chunkLength)) {
            delete[] chunk;
            delete[] chunkIndex;
            clear();
            return false;
        }

        uint32_t chunkData = (m_version >= 7) ? sizeof(ChunkHeader) : 0;
        if (chunkData < chunkLength) {
            uint32_t bodyLength = chunkLength - chunkData;
            const uint8_t* body = chunk + chunkData;

            for (uint32_t charNo = 0; charNo < 32; ++charNo) {
                if (((charNo + 1) * sizeof(uint32_t)) > bodyLength)
                    break;

                uint32_t charOffset = readU32(body + (charNo * sizeof(uint32_t)));
                if (charOffset == 0 || charOffset >= bodyLength)
                    continue;

                uint32_t glyphEnd = bodyLength;
                for (uint32_t nextChar = 0; nextChar < 32; ++nextChar) {
                    if (((nextChar + 1) * sizeof(uint32_t)) > bodyLength)
                        break;

                    uint32_t nextOffset = readU32(body + (nextChar * sizeof(uint32_t)));
                    if (nextOffset > charOffset && nextOffset < glyphEnd)
                        glyphEnd = nextOffset;
                }

                if (!appendGlyphData((chunkNo * 32) + charNo,
                                     body + charOffset,
                                     glyphEnd - charOffset)) {
                    delete[] chunk;
                    delete[] chunkIndex;
                    clear();
                    return false;
                }
            }
        }

        delete[] chunk;
    }

    delete[] chunkIndex;

    return true;
}

void Outlines::clear()
{
    delete[] m_glyphs;
    delete[] m_glyphData;

    m_glyphs = nullptr;
    m_glyphCount = 0;
    m_glyphData = nullptr;
    m_glyphDataLength = 0;
    m_glyphDataCapacity = 0;
    m_version = 0;
    m_designSize = 0;
    m_chunkCount = 0;
}

bool Outlines::reserveGlyphData(uint32_t capacity)
{
    if (capacity <= m_glyphDataCapacity)
        return true;

    uint32_t newCapacity = m_glyphDataCapacity == 0 ? 4096 : m_glyphDataCapacity;
    while (newCapacity < capacity) {
        if (newCapacity > 0x7fffffffu)
            return false;
        newCapacity *= 2;
    }

    uint8_t* newData = new uint8_t[newCapacity];
    if (newData == nullptr)
        return false;

    if (m_glyphDataLength != 0)
        memcpy(newData, m_glyphData, m_glyphDataLength);

    delete[] m_glyphData;
    m_glyphData = newData;
    m_glyphDataCapacity = newCapacity;
    return true;
}

bool Outlines::appendGlyphData(uint32_t sourceCode,
                               const uint8_t* data,
                               uint32_t length)
{
    if (sourceCode >= m_glyphCount || length == 0)
        return false;

    if (length > 0xffffffffu - m_glyphDataLength)
        return false;

    uint32_t offset = m_glyphDataLength;
    if (!reserveGlyphData(offset + length))
        return false;

    memcpy(m_glyphData + offset, data, length);
    m_glyphDataLength += length;

    m_glyphs[sourceCode].offset = offset;
    m_glyphs[sourceCode].length = length;
    return true;
}

Outlines::~Outlines()
{
    clear();
}

void Outlines::swap(Outlines& other)
{
    GlyphEntry* glyphs = m_glyphs;
    uint32_t glyphCount = m_glyphCount;
    uint8_t* glyphData = m_glyphData;
    uint32_t glyphDataLength = m_glyphDataLength;
    uint32_t glyphDataCapacity = m_glyphDataCapacity;
    uint8_t version = m_version;
    int32_t designSize = m_designSize;
    uint32_t chunkCount = m_chunkCount;

    m_glyphs = other.m_glyphs;
    m_glyphCount = other.m_glyphCount;
    m_glyphData = other.m_glyphData;
    m_glyphDataLength = other.m_glyphDataLength;
    m_glyphDataCapacity = other.m_glyphDataCapacity;
    m_version = other.m_version;
    m_designSize = other.m_designSize;
    m_chunkCount = other.m_chunkCount;

    other.m_glyphs = glyphs;
    other.m_glyphCount = glyphCount;
    other.m_glyphData = glyphData;
    other.m_glyphDataLength = glyphDataLength;
    other.m_glyphDataCapacity = glyphDataCapacity;
    other.m_version = version;
    other.m_designSize = designSize;
    other.m_chunkCount = chunkCount;
}

Outlines::GlyphData Outlines::glyphData(uint32_t sourceCode) const
{
    if (sourceCode >= m_glyphCount)
        return GlyphData();

    const GlyphEntry& glyph = m_glyphs[sourceCode];
    if (glyph.length == 0)
        return GlyphData();

    if (glyph.offset > m_glyphDataLength ||
        glyph.length > m_glyphDataLength - glyph.offset)
        return GlyphData();

    const uint8_t* data = m_glyphData + glyph.offset;
    return GlyphData(data, data + glyph.length);
}

const uint8_t* Outlines::charData(uint32_t sourceCode,
                                  uint32_t& chunkEnd) const
{
    GlyphData glyph = glyphData(sourceCode);
    if (!glyph.valid())
        return nullptr;

    chunkEnd = uint32_t(glyph.end() - m_glyphData);
    return glyph.data();
}

bool Outlines::GlyphData::readBounds(GlyphBounds& bounds) const
{
    if (!valid())
        return false;

    const uint8_t* ptr = outlineData();
    if (ptr == nullptr)
        return false;

    const uint8_t* end = m_end;
    GlyphPoint origin;
    GlyphPoint size;

    if (uses12BitCoords()) {
        if (end - ptr < 6)
            return false;

        uint32_t b0 = ptr[0];
        uint32_t b1 = ptr[1];
        uint32_t b2 = ptr[2];
        origin.x = int32_t((b0 << 20) | (b1 << 28)) >> 20;
        origin.y = int32_t((b1 << 16) | (b2 << 24)) >> 20;
        ptr += 3;

        b0 = ptr[0];
        b1 = ptr[1];
        b2 = ptr[2];
        size.x = int32_t((b0 << 20) | (b1 << 28)) >> 20;
        size.y = int32_t((b1 << 16) | (b2 << 24)) >> 20;
    } else {
        if (end - ptr < 4)
            return false;

        origin.x = int8_t(ptr[0]);
        origin.y = int8_t(ptr[1]);
        size.x = int8_t(ptr[2]);
        size.y = int8_t(ptr[3]);
    }

    bounds.x0 = origin.x;
    bounds.y0 = origin.y;
    bounds.width = size.x;
    bounds.height = size.y;
    return true;
}

bool Outlines::GlyphData::readCode(const uint8_t*& ptr, uint32_t& code) const
{
    if (ptr == nullptr || ptr > m_end || m_end - ptr < (int32_t)codeBytes())
        return false;

    if (has16BitCodes()) {
        code = ptr[0] | (uint32_t(ptr[1]) << 8);
        ptr += 2;
    } else {
        code = *ptr++;
    }

    return true;
}

bool Outlines::GlyphData::readPoint(const uint8_t*& ptr, GlyphPoint& point) const
{
    return ptr != nullptr && readGlyphPoint(ptr, m_end, uses12BitCoords(), point);
}

bool Outlines::GlyphData::readInitialCompositeReferences(CompositeReference& base,
                                                         bool& hasBase,
                                                         CompositeReference& accent,
                                                         bool& hasAccentRef) const
{
    hasBase = false;
    hasAccentRef = false;

    if (!valid())
        return false;

    const uint8_t* ptr = body();
    if (hasComposite()) {
        if (!readCode(ptr, base.sourceCode))
            return false;
        base.offset.x = 0;
        base.offset.y = 0;
        hasBase = true;
    }

    if (hasAccent()) {
        if (!readCode(ptr, accent.sourceCode))
            return false;
        if (!readPoint(ptr, accent.offset))
            return false;
        hasAccentRef = true;
    }

    return true;
}

bool Outlines::GlyphData::readCompositeInclusion(const uint8_t*& ptr,
                                                 CompositeReference& ref,
                                                 bool& finished) const
{
    finished = false;

    if (!readCode(ptr, ref.sourceCode))
        return false;

    if (ref.sourceCode == 0) {
        finished = true;
        ref.offset.x = 0;
        ref.offset.y = 0;
        return true;
    }

    return readPoint(ptr, ref.offset);
}

const uint8_t* Outlines::GlyphData::outlineData() const
{
    if (!valid())
        return nullptr;

    const uint8_t* ptr = body();

    if (hasComposite()) {
        uint32_t baseCode;
        if (!readCode(ptr, baseCode))
            return nullptr;
    }

    if (hasAccent()) {
        uint32_t accentCode;
        GlyphPoint accentOffset;
        if (!readCode(ptr, accentCode) ||
            !readPoint(ptr, accentOffset))
            return nullptr;
    }

    if (hasComposite())
        return nullptr;

    if (m_end - ptr < (int32_t)(coordBytes() * 2))
        return nullptr;

    return ptr;
}

Outlines::GlyphData::PathCursor Outlines::GlyphData::pathCursor() const
{
    if (!valid())
        return PathCursor();

    const uint8_t* outline = outlineData();
    if (outline == nullptr)
        return PathCursor();

    const uint8_t* path = outline + (coordBytes() * 2);
    if (path > m_end)
        return PathCursor();

    return PathCursor(path, m_end, uses12BitCoords());
}

bool Outlines::GlyphData::PathCursor::getPoint(GlyphPoint& point)
{
    return readGlyphPoint(m_ptr, m_end, m_twelveBitCoords, point);
}

bool Outlines::GlyphData::PathCursor::getByte(uint8_t& byte)
{
    if (m_ptr >= m_end)
        return false;

    byte = *m_ptr++;
    return true;
}

bool Outlines::GlyphData::PathCursor::next(GlyphDrawOp& op,
                                           GlyphPoint& p1,
                                           GlyphPoint& p2,
                                           GlyphPoint& p3,
                                           uint8_t& opByte)
{
    if (!getByte(opByte))
        return false;

    switch (opByte & 3) {
    case 0:
        op = GlyphDrawOp_End;
        return true;

    case 1:
        op = GlyphDrawOp_MoveTo;
        return getPoint(p1);

    case 2:
        op = GlyphDrawOp_LineTo;
        return getPoint(p1);

    case 3:
        op = GlyphDrawOp_CurveTo;
        return getPoint(p1) && getPoint(p2) && getPoint(p3);
    }

    return false;
}

} // namespace AcornFont
