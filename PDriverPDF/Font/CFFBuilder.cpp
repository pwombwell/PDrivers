#include "Core/PDriver.h"

#include "CFFBuilder.h"

#include "CIDSubset.h"
#include "Subset.h"

#include "RLibX/Utils/ScopedPtr.h"

#include <string.h>

namespace PDFFont {

static bool appendByte(RLib::Vector<uint8_t>& bytes, uint8_t byte)
{
    return bytes.append(byte);
}

static bool appendBytes(RLib::Vector<uint8_t>& bytes, const uint8_t* data, uint32_t length)
{
    for (uint32_t i = 0; i < length; ++i) {
        if (!appendByte(bytes, data[i]))
            return false;
    }

    return true;
}

static bool appendUInt16(RLib::Vector<uint8_t>& bytes, uint16_t value)
{
    return appendByte(bytes, uint8_t(value >> 8)) &&
           appendByte(bytes, uint8_t(value));
}

static uint8_t cffOffSize(uint32_t maxOffset)
{
    if (maxOffset <= 0xff)
        return 1;
    if (maxOffset <= 0xffff)
        return 2;
    if (maxOffset <= 0xffffff)
        return 3;

    return 4;
}

static bool appendOffset(RLib::Vector<uint8_t>& bytes, uint32_t offset, uint8_t offSize)
{
    for (int shift = (offSize - 1) * 8; shift >= 0; shift -= 8) {
        if (!appendByte(bytes, uint8_t(offset >> shift)))
            return false;
    }

    return true;
}

static uint32_t cffIndexLength(const uint32_t* lengths, uint16_t count)
{
    if (count == 0)
        return 2;

    uint32_t dataLength = 0;
    for (uint16_t i = 0; i < count; ++i)
        dataLength += lengths[i];

    uint8_t offSize = cffOffSize(dataLength + 1);
    return 2 + 1 + (uint32_t)(count + 1) * offSize + dataLength;
}

static bool appendIndex(RLib::Vector<uint8_t>& bytes,
                        const uint8_t* const* objects,
                        const uint32_t* lengths,
                        uint16_t count)
{
    if (!appendUInt16(bytes, count))
        return false;

    if (count == 0)
        return true;

    uint32_t dataLength = 0;
    for (uint16_t i = 0; i < count; ++i)
        dataLength += lengths[i];

    uint8_t offSize = cffOffSize(dataLength + 1);
    if (!appendByte(bytes, offSize))
        return false;

    uint32_t offset = 1;
    for (uint16_t i = 0; i < count; ++i) {
        if (!appendOffset(bytes, offset, offSize))
            return false;
        offset += lengths[i];
    }

    if (!appendOffset(bytes, offset, offSize))
        return false;

    for (uint16_t i = 0; i < count; ++i) {
        if (!appendBytes(bytes, objects[i], lengths[i]))
            return false;
    }

    return true;
}

static bool appendDictShortInt(RLib::Vector<uint8_t>& bytes, int16_t value)
{
    return appendByte(bytes, 28) &&
           appendByte(bytes, uint8_t(value >> 8)) &&
           appendByte(bytes, uint8_t(value));
}

static bool appendDictLongInt(RLib::Vector<uint8_t>& bytes, int32_t value)
{
    return appendByte(bytes, 29) &&
           appendByte(bytes, uint8_t(value >> 24)) &&
           appendByte(bytes, uint8_t(value >> 16)) &&
           appendByte(bytes, uint8_t(value >> 8)) &&
           appendByte(bytes, uint8_t(value));
}

static bool appendTopDict(RLib::Vector<uint8_t>& bytes,
                          int32_t bboxX0,
                          int32_t bboxY0,
                          int32_t bboxX1,
                          int32_t bboxY1,
                          uint16_t encodingOffset,
                          uint16_t charsetOffset,
                          uint16_t charStringsOffset,
                          uint16_t privateLength,
                          uint16_t privateOffset)
{
    if (!appendDictShortInt(bytes, (int16_t)bboxX0) ||
        !appendDictShortInt(bytes, (int16_t)bboxY0) ||
        !appendDictShortInt(bytes, (int16_t)bboxX1) ||
        !appendDictShortInt(bytes, (int16_t)bboxY1) ||
        !appendByte(bytes, 5))
        return false;

    if (!appendDictShortInt(bytes, (int16_t)encodingOffset) ||
        !appendByte(bytes, 16))
        return false;

    if (!appendDictShortInt(bytes, (int16_t)charsetOffset) ||
        !appendByte(bytes, 15))
        return false;

    if (!appendDictShortInt(bytes, (int16_t)charStringsOffset) ||
        !appendByte(bytes, 17))
        return false;

    return appendDictShortInt(bytes, (int16_t)privateLength) &&
           appendDictShortInt(bytes, (int16_t)privateOffset) &&
           appendByte(bytes, 18);
}

static bool appendCIDTopDict(RLib::Vector<uint8_t>& bytes,
                             int32_t bboxX0,
                             int32_t bboxY0,
                             int32_t bboxX1,
                             int32_t bboxY1,
                             uint32_t cidCount,
                             uint32_t charsetOffset,
                             uint32_t charStringsOffset,
                             uint32_t fdArrayOffset,
                             uint32_t fdSelectOffset)
{
    if (!appendDictShortInt(bytes, (int16_t)bboxX0) ||
        !appendDictShortInt(bytes, (int16_t)bboxY0) ||
        !appendDictShortInt(bytes, (int16_t)bboxX1) ||
        !appendDictShortInt(bytes, (int16_t)bboxY1) ||
        !appendByte(bytes, 5))
        return false;

    if (!appendDictShortInt(bytes, 391) ||
        !appendDictShortInt(bytes, 392) ||
        !appendDictShortInt(bytes, 0) ||
        !appendByte(bytes, 12) ||
        !appendByte(bytes, 30))
        return false;

    if (!appendDictLongInt(bytes, (int32_t)cidCount) ||
        !appendByte(bytes, 12) ||
        !appendByte(bytes, 34))
        return false;

    if (!appendDictLongInt(bytes, (int32_t)charsetOffset) ||
        !appendByte(bytes, 15))
        return false;

    if (!appendDictLongInt(bytes, (int32_t)charStringsOffset) ||
        !appendByte(bytes, 17))
        return false;

    if (!appendDictLongInt(bytes, (int32_t)fdArrayOffset) ||
        !appendByte(bytes, 12) ||
        !appendByte(bytes, 36))
        return false;

    return appendDictLongInt(bytes, (int32_t)fdSelectOffset) &&
           appendByte(bytes, 12) &&
           appendByte(bytes, 37);
}

static bool appendCIDFontDict(RLib::Vector<uint8_t>& bytes,
                              uint32_t privateLength,
                              uint32_t privateOffset)
{
    return appendDictLongInt(bytes, (int32_t)privateLength) &&
           appendDictLongInt(bytes, (int32_t)privateOffset) &&
           appendByte(bytes, 18);
}

static bool appendEncoding(RLib::Vector<uint8_t>& bytes, const Subset& subset)
{
    if (subset.glyphCount() > 255)
        return false;

    if (!appendByte(bytes, 0) ||
        !appendByte(bytes, (uint8_t)subset.glyphCount()))
        return false;

    for (uint32_t i = 0; i < subset.glyphCount(); ++i) {
        if (!appendByte(bytes, subset.codeAt(i)))
            return false;
    }

    return true;
}

static bool appendCIDCharset(RLib::Vector<uint8_t>& bytes, const CIDSubset& subset)
{
    if (!appendByte(bytes, 0))
        return false;

    for (uint32_t i = 0; i < subset.glyphCount(); ++i) {
        if (!appendUInt16(bytes, subset.cidAt(i)))
            return false;
    }

    return true;
}

static bool appendCIDFDSelect(RLib::Vector<uint8_t>& bytes, uint32_t glyphCount)
{
    if (!appendByte(bytes, 0))
        return false;

    for (uint32_t i = 0; i < glyphCount; ++i) {
        if (!appendByte(bytes, 0))
            return false;
    }

    return true;
}

static bool appendCharStringInt(RLib::Vector<uint8_t>& bytes, int32_t value)
{
    if (value >= -107 && value <= 107)
        return appendByte(bytes, uint8_t(value + 139));

    if (value >= 108 && value <= 1131) {
        value -= 108;
        return appendByte(bytes, uint8_t(247 + (value >> 8))) &&
               appendByte(bytes, uint8_t(value));
    }

    if (value >= -1131 && value <= -108) {
        value = -value - 108;
        return appendByte(bytes, uint8_t(251 + (value >> 8))) &&
               appendByte(bytes, uint8_t(value));
    }

    return appendDictShortInt(bytes, (int16_t)value);
}

static bool appendType2GlyphCharString(RLib::Vector<uint8_t>& bytes,
                                       const Glyph& glyph,
                                       int32_t defaultWidth)
{
    int32_t x = 0;
    int32_t y = 0;
    bool needsWidth = glyph.metrics().advanceWidth != defaultWidth;
    const GlyphPath& path = glyph.path();

    if (needsWidth) {
        if (!appendCharStringInt(bytes, glyph.metrics().advanceWidth))
            return false;
    }

    for (uint32_t i = 0; i < path.count(); ++i) {
        const GlyphPathOp& op = path.op(i);
        switch (op.type) {
        case GlyphPathOp_MoveTo:
            if (!appendCharStringInt(bytes, op.p1.x - x) ||
                !appendCharStringInt(bytes, op.p1.y - y) ||
                !appendByte(bytes, 21))
                return false;
            x = op.p1.x;
            y = op.p1.y;
            break;

        case GlyphPathOp_LineTo:
            if (!appendCharStringInt(bytes, op.p1.x - x) ||
                !appendCharStringInt(bytes, op.p1.y - y) ||
                !appendByte(bytes, 5))
                return false;
            x = op.p1.x;
            y = op.p1.y;
            break;

        case GlyphPathOp_CurveTo:
            if (!appendCharStringInt(bytes, op.p1.x - x) ||
                !appendCharStringInt(bytes, op.p1.y - y) ||
                !appendCharStringInt(bytes, op.p2.x - op.p1.x) ||
                !appendCharStringInt(bytes, op.p2.y - op.p1.y) ||
                !appendCharStringInt(bytes, op.p3.x - op.p2.x) ||
                !appendCharStringInt(bytes, op.p3.y - op.p2.y) ||
                !appendByte(bytes, 8))
                return false;
            x = op.p3.x;
            y = op.p3.y;
            break;

        case GlyphPathOp_ClosePath:
            break;
        }
    }

    return appendByte(bytes, 14);
}

static bool appendPrivateDict(RLib::Vector<uint8_t>& bytes, int32_t defaultWidth)
{
    return appendDictShortInt(bytes, (int16_t)defaultWidth) &&
           appendByte(bytes, 20) &&
           appendDictShortInt(bytes, 0) &&
           appendByte(bytes, 21);
}

bool CFFBuilder::buildType1C(const char* fontName, const Subset& subset)
{
    m_bytes.clear();

    if (fontName == nullptr || subset.empty())
        return false;

    uint32_t nameLength = (uint32_t)strlen(fontName);
    if (nameLength == 0 || nameLength > 255)
        return false;

    uint32_t glyphCount = subset.glyphCount();
    if (glyphCount >= 65535)
        return false;

    uint16_t charStringCount = (uint16_t)(glyphCount + 1);
    ScopedPtr<RLib::Vector<uint8_t> > charStrings;
    ScopedPtr<const uint8_t*> charStringObjects;
    ScopedPtr<uint32_t> charStringLengths;
    if (!charStrings.allocate(charStringCount) ||
        !charStringObjects.allocate(charStringCount) ||
        !charStringLengths.allocate(charStringCount))
        return false;

    if (!appendByte(charStrings[0], 14))
        return false;

    int32_t defaultWidth = subset.defaultWidth();
    for (uint32_t i = 0; i < glyphCount; ++i) {
        const Glyph* glyph = subset.glyphAt(i);
        if (glyph == nullptr)
            return false;
        if (!appendType2GlyphCharString(charStrings[i + 1], *glyph, defaultWidth))
            return false;
    }

    for (uint32_t i = 0; i < charStringCount; ++i) {
        charStringObjects[i] = charStrings[i].data();
        charStringLengths[i] = charStrings[i].size();
    }

    RLib::Vector<uint8_t> privateDict;
    if (!appendPrivateDict(privateDict, defaultWidth))
        return false;

    const uint8_t* nameObjects[1] = { (const uint8_t*)fontName };
    uint32_t nameLengths[1] = { nameLength };

    const uint8_t* customStringObjects[256];
    uint32_t customStringLengths[256];
    uint16_t customStringCount = 0;
    for (uint32_t i = 0; i < glyphCount; ++i) {
        const Glyph* glyph = subset.glyphAt(i);
        if (glyph->sid() < 391)
            continue;

        uint16_t customIndex = glyph->sid() - 391;
        if (customIndex >= 256)
            return false;

        while (customStringCount <= customIndex) {
            customStringObjects[customStringCount] = (const uint8_t*)"";
            customStringLengths[customStringCount] = 0;
            ++customStringCount;
        }

        customStringObjects[customIndex] = (const uint8_t*)glyph->name();
        customStringLengths[customIndex] = (uint32_t)strlen(glyph->name());
    }

    uint32_t topDictLength[1] = { 32 };
    uint32_t stringIndexLength = cffIndexLength(customStringLengths,
                                                customStringCount);
    uint32_t globalSubrIndexLength = 2;

    uint16_t encodingOffset = (uint16_t)(4 +
                                         cffIndexLength(nameLengths, 1) +
                                         cffIndexLength(topDictLength, 1) +
                                         stringIndexLength +
                                         globalSubrIndexLength);
    uint16_t charsetOffset = encodingOffset + 2 + glyphCount;
    uint16_t charStringsOffset = charsetOffset + 1 + (glyphCount * 2);
    uint16_t privateOffset = (uint16_t)(charStringsOffset +
                                        cffIndexLength(charStringLengths.get(),
                                                       charStringCount));

    RLib::Vector<uint8_t> topDict;
    if (!topDict.reserve(topDictLength[0]))
        return false;

    int32_t bboxX0;
    int32_t bboxY0;
    int32_t bboxX1;
    int32_t bboxY1;
    subset.fontBBox(bboxX0, bboxY0, bboxX1, bboxY1);

    if (!appendTopDict(topDict,
                       bboxX0,
                       bboxY0,
                       bboxX1,
                       bboxY1,
                       encodingOffset,
                       charsetOffset,
                       charStringsOffset,
                       privateDict.size(),
                       privateOffset))
        return false;

    const uint8_t* topDictObjects[1] = { topDict.data() };

    if (!m_bytes.reserve(privateOffset + privateDict.size()))
        return false;

    if (!appendByte(m_bytes, 1) ||
        !appendByte(m_bytes, 0) ||
        !appendByte(m_bytes, 4) ||
        !appendByte(m_bytes, 4))
        return false;

    if (!appendIndex(m_bytes, nameObjects, nameLengths, 1))
        return false;
    if (!appendIndex(m_bytes, topDictObjects, topDictLength, 1))
        return false;
    if (!appendIndex(m_bytes,
                     customStringObjects,
                     customStringLengths,
                     customStringCount))
        return false;
    if (!appendUInt16(m_bytes, 0))
        return false;

    if (!appendEncoding(m_bytes, subset))
        return false;

    if (!appendByte(m_bytes, 0))
        return false;

    for (uint16_t i = 0; i < glyphCount; ++i) {
        if (!appendUInt16(m_bytes, subset.glyphAt(i)->sid()))
            return false;
    }

    if (!appendIndex(m_bytes,
                     charStringObjects.get(),
                     charStringLengths.get(),
                     charStringCount))
        return false;

    return appendBytes(m_bytes, privateDict.data(), privateDict.size());
}

bool CFFBuilder::buildCIDType0C(const char* fontName, const CIDSubset& subset)
{
    m_bytes.clear();

    if (fontName == nullptr || subset.empty())
        return false;

    uint32_t nameLength = (uint32_t)strlen(fontName);
    if (nameLength == 0 || nameLength > 255)
        return false;

    uint32_t glyphCount = subset.glyphCount();
    if (glyphCount >= 65535)
        return false;

    uint16_t charStringCount = (uint16_t)(glyphCount + 1);
    ScopedPtr<RLib::Vector<uint8_t> > charStrings;
    ScopedPtr<const uint8_t*> charStringObjects;
    ScopedPtr<uint32_t> charStringLengths;
    if (!charStrings.allocate(charStringCount) ||
        !charStringObjects.allocate(charStringCount) ||
        !charStringLengths.allocate(charStringCount))
        return false;

    if (!appendByte(charStrings[0], 14))
        return false;

    int32_t defaultWidth = subset.defaultWidth();
    for (uint32_t i = 0; i < glyphCount; ++i) {
        const Glyph* glyph = subset.glyphAt(i);
        if (glyph == nullptr)
            return false;
        if (!appendType2GlyphCharString(charStrings[i + 1], *glyph, defaultWidth))
            return false;
    }

    for (uint32_t i = 0; i < charStringCount; ++i) {
        charStringObjects[i] = charStrings[i].data();
        charStringLengths[i] = charStrings[i].size();
    }

    RLib::Vector<uint8_t> privateDict;
    if (!appendPrivateDict(privateDict, defaultWidth))
        return false;

    const uint8_t* nameObjects[1] = { (const uint8_t*)fontName };
    uint32_t nameLengths[1] = { nameLength };

    const uint8_t* stringObjects[2] = {
        (const uint8_t*)"Adobe",
        (const uint8_t*)"Identity"
    };
    uint32_t stringLengths[2] = { 5, 8 };

    uint32_t topDictLength[1] = { 57 };
    uint32_t fdDictLength[1] = { 11 };

    uint32_t nameIndexLength = cffIndexLength(nameLengths, 1);
    uint32_t topDictIndexLength = cffIndexLength(topDictLength, 1);
    uint32_t stringIndexLength = cffIndexLength(stringLengths, 2);
    uint32_t globalSubrIndexLength = 2;
    uint32_t charStringsIndexLength = cffIndexLength(charStringLengths.get(),
                                                     charStringCount);
    uint32_t fdArrayIndexLength = cffIndexLength(fdDictLength, 1);

    uint32_t charsetOffset = 4 +
                             nameIndexLength +
                             topDictIndexLength +
                             stringIndexLength +
                             globalSubrIndexLength;
    uint32_t charStringsOffset = charsetOffset + 1 + (glyphCount * 2);
    uint32_t fdArrayOffset = charStringsOffset + charStringsIndexLength;
    uint32_t fdSelectOffset = fdArrayOffset + fdArrayIndexLength;
    uint32_t privateOffset = fdSelectOffset + 1 + charStringCount;

    RLib::Vector<uint8_t> topDict;
    if (!topDict.reserve(topDictLength[0]))
        return false;

    int32_t bboxX0;
    int32_t bboxY0;
    int32_t bboxX1;
    int32_t bboxY1;
    subset.fontBBox(bboxX0, bboxY0, bboxX1, bboxY1);

    if (!appendCIDTopDict(topDict,
                          bboxX0,
                          bboxY0,
                          bboxX1,
                          bboxY1,
                          (uint32_t)subset.maxCID() + 1,
                          charsetOffset,
                          charStringsOffset,
                          fdArrayOffset,
                          fdSelectOffset))
        return false;

    RLib::Vector<uint8_t> fdDict;
    if (!appendCIDFontDict(fdDict, privateDict.size(), privateOffset))
        return false;

    const uint8_t* topDictObjects[1] = { topDict.data() };
    const uint8_t* fdDictObjects[1] = { fdDict.data() };

    if (!m_bytes.reserve(privateOffset + privateDict.size()))
        return false;

    if (!appendByte(m_bytes, 1) ||
        !appendByte(m_bytes, 0) ||
        !appendByte(m_bytes, 4) ||
        !appendByte(m_bytes, 4))
        return false;

    if (!appendIndex(m_bytes, nameObjects, nameLengths, 1))
        return false;
    if (!appendIndex(m_bytes, topDictObjects, topDictLength, 1))
        return false;
    if (!appendIndex(m_bytes, stringObjects, stringLengths, 2))
        return false;
    if (!appendUInt16(m_bytes, 0))
        return false;

    if (!appendCIDCharset(m_bytes, subset))
        return false;
    if (!appendIndex(m_bytes,
                     charStringObjects.get(),
                     charStringLengths.get(),
                     charStringCount))
        return false;
    if (!appendIndex(m_bytes, fdDictObjects, fdDictLength, 1))
        return false;
    if (!appendCIDFDSelect(m_bytes, charStringCount))
        return false;

    return appendBytes(m_bytes, privateDict.data(), privateDict.size());
}

bool CFFBuilder::buildSyntheticA(const char* fontName)
{
    GlyphMetrics metrics;
    metrics.advanceWidth = 600;
    metrics.bbox.set(0, 0, 600, 700);

    Subset subset;
    Glyph* glyph = subset.addGlyph('A', "A", 34, metrics);
    if (glyph == nullptr)
        return false;

    if (!glyph->path().moveTo(50, 0) ||
        !glyph->path().lineTo(550, 0) ||
        !glyph->path().lineTo(550, 700) ||
        !glyph->path().lineTo(50, 700) ||
        !glyph->path().lineTo(50, 0) ||
        !glyph->path().closePath())
        return false;

    return buildType1C(fontName, subset);
}

} // namespace PDFFont
