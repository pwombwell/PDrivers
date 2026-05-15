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

} // namespace AcornFont
