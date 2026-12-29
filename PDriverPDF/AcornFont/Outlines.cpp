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

static const uint32_t ChunkFlag_HSubpixel = 1u << 0;
static const uint32_t ChunkFlag_VSubpixel = 1u << 1;
static const uint32_t ChunkFlag_Dependencies = 1u << 7;
static const uint32_t ChunkFlag_Present = 1u << 31;
static const uint32_t ScaffoldFlag_KnownMask = 0x0000000fu;
static const uint32_t ScaffoldFlag_NonZeroWinding = 1u << 2;

static bool hasRange(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

static bool checkedAdd(uint32_t value, uint32_t add, uint32_t& result)
{
    if (add > 0xffffffffu - value)
        return false;

    result = value + add;
    return true;
}

static bool chunkFlagsAreValid(uint32_t flags)
{
    const uint32_t known = ChunkFlag_HSubpixel |
                           ChunkFlag_VSubpixel |
                           ChunkFlag_Dependencies |
                           ChunkFlag_Present;

    return (flags & ChunkFlag_Present) != 0 &&
           (flags & ~known) == 0;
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
    , m_nonZeroWinding(false)
{
}

bool Outlines::load(const char* path)
{
    clear();

    FileReader file;
    if (!file.open(path))
        return false;

    uint8_t* data = nullptr;
    uint32_t length = 0;
    if (!file.readAll(data, length))
        return false;

    if (length < sizeof(Outlines::Header)) {
        delete[] data;
        return false;
    }

    Header header;
    memcpy(&header, data, sizeof(header));

    int32_t designSize = header.designSize;
    if (memcmp(header.tag, "FONT", 4) != 0 ||
        header.bitsPerPixel != 0 ||
        header.version < 4 ||
        header.version > 8 ||
        designSize <= 0) {
        delete[] data;
        return false;
    }

    uint32_t chunkIndexOffset = 0;
    uint32_t chunkCount = 0;
    bool nonZeroWinding = false;
    if (header.version < 8) {
        chunkIndexOffset = sizeof(Outlines::Header);
        chunkCount = 8;
    } else {
        if (length < sizeof(Header) + sizeof(HeaderV8)) {
            delete[] data;
            return false;
        }

        HeaderV8 headerV8;
        memcpy(&headerV8, data + sizeof(Header), sizeof(headerV8));

        chunkIndexOffset = headerV8.chunkIndexOffset;
        chunkCount = headerV8.chunkCount;
        nonZeroWinding = (headerV8.scaffoldFlags & ScaffoldFlag_NonZeroWinding) != 0;

        if ((headerV8.scaffoldFlags & ~ScaffoldFlag_KnownMask) != 0) {
            delete[] data;
            return false;
        }

        for (uint32_t i = 0; i < 5; ++i) {
            if (headerV8.reserved[i] != 0) {
                delete[] data;
                return false;
            }
        }
    }

    if (chunkCount == 0 || chunkCount > 0xffffffffu / 32) {
        delete[] data;
        return false;
    }

    uint32_t indexBytes = (chunkCount + 1) * sizeof(uint32_t);
    if (!hasRange(length, chunkIndexOffset, indexBytes)) {
        delete[] data;
        return false;
    }

    const uint8_t* chunkIndex = data + chunkIndexOffset;
    uint32_t previousOffset = 0;
    for (uint32_t i = 0; i <= chunkCount; ++i) {
        uint32_t offset = readU32(chunkIndex + (i * sizeof(uint32_t)));
        if (offset > length || (i != 0 && offset < previousOffset)) {
            delete[] data;
            return false;
        }

        previousOffset = offset;
    }

    uint32_t glyphCount = chunkCount * 32;
    GlyphEntry* glyphs = new GlyphEntry[glyphCount];
    if (glyphs == nullptr) {
        delete[] data;
        return false;
    }
    memset(glyphs, 0, sizeof(GlyphEntry) * glyphCount);

    m_glyphs = glyphs;
    m_glyphCount = glyphCount;
    m_version = header.version;
    m_designSize = designSize;
    m_chunkCount = chunkCount;
    m_nonZeroWinding = nonZeroWinding;

    for (uint32_t chunkNo = 0; chunkNo < chunkCount; ++chunkNo) {
        uint32_t chunkStart = readU32(chunkIndex + (chunkNo * sizeof(uint32_t)));
        uint32_t chunkEnd = readU32(chunkIndex + ((chunkNo + 1) * sizeof(uint32_t)));
        if (chunkStart == chunkEnd)
            continue;

        uint32_t chunkLength = chunkEnd - chunkStart;
        if (!hasRange(length, chunkStart, chunkLength)) {
            delete[] data;
            clear();
            return false;
        }

        const uint8_t* chunk = data + chunkStart;
        uint32_t chunkHeaderSize = 0;
        uint32_t flags = 0;
        if (m_version >= 7) {
            if (chunkLength < sizeof(ChunkHeader)) {
                delete[] data;
                clear();
                return false;
            }

            chunkHeaderSize = sizeof(ChunkHeader);
            flags = readU32(chunk);
            if (!chunkFlagsAreValid(flags)) {
                delete[] data;
                clear();
                return false;
            }
        } else if (m_version >= 6) {
            flags = ChunkFlag_Dependencies;
        }

        uint32_t bodyLength = chunkLength - chunkHeaderSize;
        const uint8_t* body = chunk + chunkHeaderSize;
        if (bodyLength < 32 * sizeof(uint32_t)) {
            delete[] data;
            clear();
            return false;
        }

        uint32_t minCharOffset = 32 * sizeof(uint32_t);
        if ((flags & ChunkFlag_Dependencies) != 0) {
            uint32_t dependencyBytes = (chunkCount + 7) / 8;
            if (!checkedAdd(minCharOffset, dependencyBytes, minCharOffset) ||
                minCharOffset > bodyLength) {
                delete[] data;
                clear();
                return false;
            }
        }

        for (uint32_t charNo = 0; charNo < 32; ++charNo) {
            uint32_t charOffset = readU32(body + (charNo * sizeof(uint32_t)));
            if (charOffset == 0)
                continue;

            if (charOffset < minCharOffset || charOffset >= bodyLength) {
                delete[] data;
                clear();
                return false;
            }

            uint32_t glyphEnd = bodyLength;
            for (uint32_t nextChar = 0; nextChar < 32; ++nextChar) {
                uint32_t nextOffset = readU32(body + (nextChar * sizeof(uint32_t)));
                if (nextOffset > charOffset && nextOffset < glyphEnd)
                    glyphEnd = nextOffset;
            }

            if (glyphEnd <= charOffset ||
                !appendGlyphData((chunkNo * 32) + charNo,
                                 body + charOffset,
                                 glyphEnd - charOffset)) {
                delete[] data;
                clear();
                return false;
            }
        }
    }

    delete[] data;

    if (!m_sourcePath.init(path)) {
        clear();
        return false;
    }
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
    m_nonZeroWinding = false;
    m_sourcePath.clear();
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
    bool nonZeroWinding = m_nonZeroWinding;
    Utils::String sourcePath = m_sourcePath;

    m_glyphs = other.m_glyphs;
    m_glyphCount = other.m_glyphCount;
    m_glyphData = other.m_glyphData;
    m_glyphDataLength = other.m_glyphDataLength;
    m_glyphDataCapacity = other.m_glyphDataCapacity;
    m_version = other.m_version;
    m_designSize = other.m_designSize;
    m_chunkCount = other.m_chunkCount;
    m_nonZeroWinding = other.m_nonZeroWinding;
    m_sourcePath = other.m_sourcePath;

    other.m_glyphs = glyphs;
    other.m_glyphCount = glyphCount;
    other.m_glyphData = glyphData;
    other.m_glyphDataLength = glyphDataLength;
    other.m_glyphDataCapacity = glyphDataCapacity;
    other.m_version = version;
    other.m_designSize = designSize;
    other.m_chunkCount = chunkCount;
    other.m_nonZeroWinding = nonZeroWinding;
    other.m_sourcePath = sourcePath;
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
