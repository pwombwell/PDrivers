#include "Core/PDriver.h"

#include "Outlines.h"

#include <string.h>

namespace AcornFont {

Outlines::Outlines()
    : m_buffer()
    , m_version(0)
    , m_designSize(0)
    , m_chunkIndexOffset(0)
    , m_chunkCount(0)
{
}

bool Outlines::load(FileBuffer& buffer)
{
    if (buffer.length() < sizeof(Outlines::Header))
        return false;

    const Header* header = (const Header*)buffer.data();
    if (memcmp(header->tag, "FONT", 4) != 0)
        return false;

    int32_t designSize = header->designSize;
    if (designSize <= 0)
        return false;

    uint32_t chunkIndexOffset;
    uint32_t chunkCount;
    if (header->version < 8) {
        chunkIndexOffset = sizeof(Outlines::Header);
        chunkCount = 8;
    } else {
        if (buffer.length() < sizeof(Header) + sizeof(HeaderV8))
            return false;

        const HeaderV8* headerV8 =
            (const HeaderV8*)(buffer.data() +
                                           sizeof(Header));
        chunkIndexOffset = headerV8->chunkIndexOffset;
        chunkCount = headerV8->chunkCount;
    }

    if (chunkCount == 0 ||
        chunkIndexOffset + ((chunkCount + 1) * 4) > buffer.length())
        return false;

    m_buffer.swap(buffer);
    m_version = header->version;
    m_designSize = designSize;
    m_chunkIndexOffset = chunkIndexOffset;
    m_chunkCount = chunkCount;

    return true;
}

void Outlines::swap(Outlines& other)
{
    m_buffer.swap(other.m_buffer);

    uint8_t version = m_version;
    int32_t designSize = m_designSize;
    uint32_t chunkIndexOffset = m_chunkIndexOffset;
    uint32_t chunkCount = m_chunkCount;

    m_version = other.m_version;
    m_designSize = other.m_designSize;
    m_chunkIndexOffset = other.m_chunkIndexOffset;
    m_chunkCount = other.m_chunkCount;

    other.m_version = version;
    other.m_designSize = designSize;
    other.m_chunkIndexOffset = chunkIndexOffset;
    other.m_chunkCount = chunkCount;
}

Outlines::GlyphData Outlines::glyphData(uint32_t sourceCode) const
{
    uint32_t chunkNo = sourceCode / 32;
    uint32_t charNo = sourceCode % 32;
    if (chunkNo >= m_chunkCount)
        return GlyphData();

    const uint8_t* outlines = m_buffer.data();
    const uint32_t* chunkIndex = (const uint32_t*)(outlines + m_chunkIndexOffset);
    uint32_t chunkStart = chunkIndex[chunkNo];
    uint32_t chunkEnd = chunkIndex[chunkNo + 1];
    if (chunkStart >= chunkEnd || chunkEnd > m_buffer.length())
        return GlyphData();

    uint32_t chunkData = chunkStart;
    if (m_version >= 7)
        chunkData += sizeof(ChunkHeader);

    if (chunkData + ((charNo + 1) * 4) > chunkEnd)
        return GlyphData();

    const uint32_t* charIndex = (const uint32_t*)(outlines + chunkData);
    uint32_t charOffset = charIndex[charNo];
    if (charOffset == 0 || chunkData + charOffset >= chunkEnd)
        return GlyphData();

    const uint8_t* data = outlines + chunkData + charOffset;
    return GlyphData(data, outlines + chunkEnd);
}

const uint8_t* Outlines::charData(uint32_t sourceCode,
                                  uint32_t& chunkEnd) const
{
    GlyphData glyph = glyphData(sourceCode);
    if (!glyph.valid())
        return nullptr;

    chunkEnd = uint32_t(glyph.end() - m_buffer.data());
    return glyph.data();
}

bool Outlines::GlyphData::readBounds(GlyphBounds& bounds) const
{
    if (!valid())
        return false;

    const uint8_t* ptr = body();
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

Outlines::GlyphData::PathCursor Outlines::GlyphData::pathCursor() const
{
    if (!valid())
        return PathCursor();

    const uint8_t* path = body() + (coordBytes() * 2);
    if (path > m_end)
        return PathCursor();

    return PathCursor(path, m_end, uses12BitCoords());
}

bool Outlines::GlyphData::PathCursor::getPoint(GlyphPoint& point)
{
    if (m_twelveBitCoords) {
        if (m_end - m_ptr < 3)
            return false;

        uint32_t b0 = m_ptr[0];
        uint32_t b1 = m_ptr[1];
        uint32_t b2 = m_ptr[2];
        point.x = int32_t((b0 << 20) | (b1 << 28)) >> 20;
        point.y = int32_t((b1 << 16) | (b2 << 24)) >> 20;
        m_ptr += 3;
        return true;
    }

    if (m_end - m_ptr < 2)
        return false;

    point.x = int8_t(*m_ptr++);
    point.y = int8_t(*m_ptr++);
    return true;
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
                                           GlyphPoint& p3)
{
    uint8_t opByte;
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
