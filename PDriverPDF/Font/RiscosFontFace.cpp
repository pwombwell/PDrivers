#include "Core/PDriver.h"

#include "RiscosFontFace.h"

#include "CIDSubset.h"

#include "RLibX/Utils/Debug.h"
#include "RLib/Font/Identifier.h"

#include <stdio.h>
#include <string.h>

#ifdef __CC_NORCROFT
#define SEPARATOR '.'
#else
#define SEPARATOR '/'
#endif

namespace PDFFont {

static const uint8_t CharFlag_12BitCoords = 1u << 0;
static const uint8_t CharFlag_Outline = 1u << 3;
static const uint8_t CharFlag_Composite = 1u << 4;
static const uint8_t CharFlag_Accent = 1u << 5;

static uint16_t readU16(const uint8_t* p)
{
    return uint16_t(p[0] | (p[1] << 8));
}

static int16_t readS16(const uint8_t* p)
{
    return int16_t(readU16(p));
}

static uint32_t readU32(const uint8_t* p)
{
    return uint32_t(p[0]) |
           (uint32_t(p[1]) << 8) |
           (uint32_t(p[2]) << 16) |
           (uint32_t(p[3]) << 24);
}

static bool makePath(char* out, uint32_t outSize, const char* directory, const char* leaf)
{
    uint32_t directoryLength = (uint32_t)strlen(directory);
    uint32_t leafLength = (uint32_t)strlen(leaf);

#ifdef __CC_NORCROFT
    bool needsSeparator = true;
#else
    bool needsSeparator = directoryLength != 0 &&
                          directory[directoryLength - 1] != SEPARATOR;
#endif

    uint32_t total = directoryLength + (needsSeparator ? 1 : 0) + leafLength + 1;
    if (total > outSize)
        return false;

    memcpy(out, directory, directoryLength);
    uint32_t pos = directoryLength;
    if (needsSeparator)
        out[pos++] = SEPARATOR;
    memcpy(out + pos, leaf, leafLength + 1);

    debugLog("[makePath] trying to load:%s", out);
    return true;
}

static bool makeAliasDirectory(char* out,
                               uint32_t outSize,
                               const char* prefix,
                               uint32_t prefixLength,
                               const Utils::StringView& aliasName)
{
    uint32_t pos = 0;
    if (prefixLength + 1 > outSize)
        return false;

    memcpy(out, prefix, prefixLength);
    pos = prefixLength;

    if (pos != 0 && out[pos - 1] != SEPARATOR) {
        if (pos + 1 >= outSize)
            return false;
        out[pos++] = SEPARATOR;
    }

    const char* ptr = aliasName.data();
    const char* end = aliasName.end();
    while (ptr < end) {
        if (pos + 1 >= outSize)
            return false;
        out[pos++] = (*ptr == '.') ? SEPARATOR : *ptr;
        ++ptr;
    }

    out[pos] = '\0';
    return true;
}

static bool copyString(char* out, uint32_t outSize, const char* text)
{
    uint32_t length = (uint32_t)strlen(text);
    if (length + 1 > outSize)
        return false;

    memcpy(out, text, length + 1);
    return true;
}

static bool readMatrixComponent(const char*& ptr,
                                const char* end,
                                int32_t& value)
{
    while (ptr < end && (*ptr == ' ' || *ptr == '\t'))
        ++ptr;

    bool negative = false;
    if (ptr < end && (*ptr == '-' || *ptr == '+'))
        negative = *ptr++ == '-';

    if (ptr >= end || *ptr < '0' || *ptr > '9')
        return false;

    int32_t result = 0;
    while (ptr < end && *ptr >= '0' && *ptr <= '9')
        result = result * 10 + (*ptr++ - '0');

    value = negative ? -result : result;
    return true;
}

static bool readFontTransform(const Utils::StringView& text,
                              Font::FindTransform& matrix)
{
    if (text.isNull())
        return false;

    const char* ptr = text.data();
    const char* end = text.end();
    int32_t raw[6];
    for (uint32_t i = 0; i < 6; ++i) {
        if (!readMatrixComponent(ptr, end, raw[i]))
            return false;
    }

    matrix.setRaw(raw);
    return true;
}

class CharReader
{
public:
    CharReader(const uint8_t* ptr, const uint8_t* end, bool twelveBitCoords)
        : m_ptr(ptr)
        , m_end(end)
        , m_twelveBitCoords(twelveBitCoords)
    {}

    bool getCoords(int32_t& x, int32_t& y)
    {
        if (m_twelveBitCoords) {
            if (m_end - m_ptr < 3)
                return false;

            uint32_t b0 = m_ptr[0];
            uint32_t b1 = m_ptr[1];
            uint32_t b2 = m_ptr[2];
            x = int32_t((b0 << 20) | (b1 << 28)) >> 20;
            y = int32_t((b1 << 16) | (b2 << 24)) >> 20;
            m_ptr += 3;
            return true;
        }

        if (m_end - m_ptr < 2)
            return false;

        x = int8_t(*m_ptr++);
        y = int8_t(*m_ptr++);
        return true;
    }

    bool getByte(uint8_t& byte)
    {
        if (m_ptr >= m_end)
            return false;

        byte = *m_ptr++;
        return true;
    }

private:
    const uint8_t* m_ptr;
    const uint8_t* m_end;
    bool           m_twelveBitCoords;
};

FileBuffer::FileBuffer()
    : m_data(nullptr)
    , m_length(0)
{
}

FileBuffer::~FileBuffer()
{
    delete[] m_data;
}

bool FileBuffer::load(const char* path)
{
    FILE* file = fopen(path, "rb");
    if (file == nullptr)
        return false;

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return false;
    }

    long length = ftell(file);
    if (length <= 0) {
        fclose(file);
        return false;
    }

    if (fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return false;
    }

    uint8_t* data = new uint8_t[length];
    if (data == nullptr) {
        fclose(file);
        return false;
    }

    bool ok = fread(data, 1, length, file) == (size_t)length;
    fclose(file);
    if (!ok) {
        delete[] data;
        return false;
    }

    delete[] m_data;
    m_data = data;
    m_length = (uint32_t)length;
    return true;
}

RiscosFontFace::RiscosFontFace()
    : m_outlines()
    , m_metrics()
    , m_outlineVersion(0)
    , m_designSize(0)
    , m_chunkIndexOffset(0)
    , m_chunkCount(0)
    , m_metricMapOffset(0)
    , m_metricMapSize(0)
    , m_metricWidthsOffset(0)
    , m_metricCharCount(0)
    , m_transformUsed(false)
{
    m_resolvedDirectory[0] = '\0';
    clearTransform();
}

bool RiscosFontFace::loadFirstExisting(FileBuffer& buffer,
                                       const char* directory,
                                       const char* leaf1,
                                       const char* leaf2,
                                       const char* leaf3,
                                       const char* leaf4) const
{
    char path[768];
    if (makePath(path, sizeof(path), directory, leaf1) && buffer.load(path))
        return true;

    if (makePath(path, sizeof(path), directory, leaf2) && buffer.load(path))
        return true;

    if (makePath(path, sizeof(path), directory, leaf3) && buffer.load(path))
        return true;

    return makePath(path, sizeof(path), directory, leaf4) && buffer.load(path);
}

bool RiscosFontFace::load(const char* directory)
{
    return load(directory, 0);
}

bool RiscosFontFace::load(const char* directory, uint32_t encoding)
{
    clearTransform();

    return loadResolved(directory, encoding, 0);
}

bool RiscosFontFace::loadResolved(const char* directory, uint32_t encoding, uint32_t depth)
{
    char outlineLeaf[32];
    char outlineLeafNoType[32];
    char metricLeaf[32];
    char metricLeafNoType[32];
    int outlineLeafLength = snprintf(outlineLeaf,
                                     sizeof(outlineLeaf),
                                     "Outlines%u,ff6",
                                     (unsigned)encoding);
    int outlineLeafNoTypeLength = snprintf(outlineLeafNoType,
                                           sizeof(outlineLeafNoType),
                                           "Outlines%u",
                                           (unsigned)encoding);
    int metricLeafLength = snprintf(metricLeaf,
                                    sizeof(metricLeaf),
                                    "IntMetric%u,ff6",
                                    (unsigned)encoding);
    int metricLeafNoTypeLength = snprintf(metricLeafNoType,
                                          sizeof(metricLeafNoType),
                                          "IntMetric%u",
                                          (unsigned)encoding);
    if (outlineLeafLength < 0 ||
        outlineLeafNoTypeLength < 0 ||
        metricLeafLength < 0 ||
        metricLeafNoTypeLength < 0 ||
        (uint32_t)outlineLeafLength >= sizeof(outlineLeaf) ||
        (uint32_t)outlineLeafNoTypeLength >= sizeof(outlineLeafNoType) ||
        (uint32_t)metricLeafLength >= sizeof(metricLeaf) ||
        (uint32_t)metricLeafNoTypeLength >= sizeof(metricLeafNoType))
        return false;

    debugLog("[loadResolved] dir:%s leaf:%s", directory, outlineLeaf);
    if (!loadFirstExisting(m_outlines,
                           directory,
                           outlineLeaf,
                           "Outlines,ff6",
                           outlineLeafNoType,
                           "Outlines"))
        return false;
    if (m_outlines.length() < 4 || memcmp(m_outlines.data(), "FONT", 4) != 0) {
        if (!loadAliasedOutlines(directory,
                                 outlineLeaf,
                                 "Outlines,ff6",
                                 outlineLeafNoType,
                                 "Outlines",
                                 depth))
            return false;
    } else {
        if (!copyString(m_resolvedDirectory, sizeof(m_resolvedDirectory), directory))
            return false;
    }

    if (!loadFirstExisting(m_metrics,
                           directory,
                           metricLeaf,
                           "IntMetrics,ff6",
                           metricLeafNoType,
                           "IntMetrics"))
        return false;

    const uint8_t* outlines = m_outlines.data();
    if (m_outlines.length() < 56 || memcmp(outlines, "FONT", 4) != 0)
        return false;

    m_outlineVersion = outlines[5];
    m_designSize = readU16(outlines + 6);
    if (m_designSize <= 0)
        return false;

    if (m_outlineVersion < 8) {
        m_chunkIndexOffset = 16;
        m_chunkCount = 8;
    } else {
        m_chunkIndexOffset = readU32(outlines + 16);
        m_chunkCount = readU32(outlines + 20);
    }

    if (m_chunkCount == 0 ||
        m_chunkIndexOffset + ((m_chunkCount + 1) * 4) > m_outlines.length())
        return false;

    const uint8_t* metrics = m_metrics.data();
    if (m_metrics.length() < 54)
        return false;

    if (readU32(metrics + 40) != 16 || readU32(metrics + 44) != 16)
        return false;

    uint8_t version = metrics[49];
    if (version != 0 && version != 2)
        return false;

    uint8_t flags = metrics[50];
    m_metricCharCount = metrics[48] + (uint32_t(metrics[51]) * 256);
    m_metricMapOffset = 52;
    m_metricMapSize = 256;

    if ((flags & (1u << 5)) != 0) {
        if (m_metricMapOffset + 2 > m_metrics.length())
            return false;
        m_metricMapSize = readU16(metrics + m_metricMapOffset);
        m_metricMapOffset += 2;
    }

    if (m_metricMapOffset + m_metricMapSize > m_metrics.length())
        return false;

    m_metricWidthsOffset = 0;
    if ((flags & (1u << 1)) == 0) {
        m_metricWidthsOffset = m_metricMapOffset + m_metricMapSize;
        if ((flags & 1u) == 0)
            m_metricWidthsOffset += m_metricCharCount * 8;
        if (m_metricWidthsOffset + (m_metricCharCount * 2) > m_metrics.length())
            return false;
    }

    return true;
}

bool RiscosFontFace::loadAliasedOutlines(const char* directory,
                                         const char* leaf1,
                                         const char* leaf2,
                                         const char* leaf3,
                                         const char* leaf4,
                                         uint32_t depth)
{
    if (depth >= 4)
        return false;

    char aliasText[512];
    uint32_t aliasLength = 0;
    const uint8_t* aliasData = m_outlines.data();
    while (aliasLength + 1 < sizeof(aliasText) &&
           aliasLength < m_outlines.length() &&
           aliasData[aliasLength] >= 32) {
        aliasText[aliasLength] = (char)aliasData[aliasLength];
        ++aliasLength;
    }
    aliasText[aliasLength] = '\0';

    Utils::StringView aliasTextView(aliasText, aliasLength);
    Font::Identifier aliasId(aliasTextView);
    Utils::StringView aliasName = aliasId.locateName();
    if (aliasName.isNull())
        return false;

    char aliasDirectory[768];
    uint32_t prefixLength = (uint32_t)strlen(directory);

    for (;;) {
        if (makeAliasDirectory(aliasDirectory,
                               sizeof(aliasDirectory),
                               directory,
                               prefixLength,
                               aliasName) &&
            loadFirstExisting(m_outlines,
                              aliasDirectory,
                              leaf1,
                              leaf2,
                              leaf3,
                              leaf4)) {
            if (m_outlines.length() >= 4 && memcmp(m_outlines.data(), "FONT", 4) == 0) {
                if (!copyString(m_resolvedDirectory,
                                sizeof(m_resolvedDirectory),
                                aliasDirectory))
                    return false;

                Font::FindTransform matrix;
                if (readFontTransform(aliasId.findField(Font::Identifier::Field_Matrix), matrix)) {
                    m_transform.append(matrix);
                    m_transformUsed = !m_transform.isIdentity();
                }

                return true;
            }

            if (!loadAliasedOutlines(aliasDirectory,
                                      leaf1,
                                      leaf2,
                                      leaf3,
                                      leaf4,
                                      depth + 1))
                return false;

            Font::FindTransform matrix;
            if (readFontTransform(aliasId.findField(Font::Identifier::Field_Matrix), matrix)) {
                m_transform.append(matrix);
                m_transformUsed = !m_transform.isIdentity();
            }

            return true;
        }

        if (prefixLength == 0)
            break;

        while (prefixLength > 0 &&
               (directory[prefixLength - 1] == SEPARATOR))
            --prefixLength;
        while (prefixLength > 0 && directory[prefixLength - 1] != SEPARATOR)
            --prefixLength;
        if (prefixLength > 0 && directory[prefixLength - 1] == SEPARATOR)
            --prefixLength;
    }

    return false;
}

void RiscosFontFace::clearTransform()
{
    m_transformUsed = false;
    m_transform = Font::FindTransform::identity();
}

int32_t RiscosFontFace::scaled(int32_t value) const
{
    return (value * 1000) / m_designSize;
}

int32_t RiscosFontFace::widthForCode(uint32_t sourceCode) const
{
    if (m_metricWidthsOffset == 0)
        return 0;

    uint32_t index = sourceCode;
    if (m_metricMapSize != 0) {
        if (sourceCode >= m_metricMapSize)
            return 0;
        index = m_metrics.data()[m_metricMapOffset + sourceCode];
    }

    if (index >= m_metricCharCount)
        return 0;

    return readS16(m_metrics.data() + m_metricWidthsOffset + (index * 2));
}

const uint8_t* RiscosFontFace::charData(uint32_t sourceCode,
                                        uint32_t& chunkEnd) const
{
    uint32_t chunkNo = sourceCode / 32;
    uint32_t charNo = sourceCode % 32;
    if (chunkNo >= m_chunkCount)
        return nullptr;

    const uint8_t* outlines = m_outlines.data();
    uint32_t chunkStart = readU32(outlines + m_chunkIndexOffset + (chunkNo * 4));
    chunkEnd = readU32(outlines + m_chunkIndexOffset + ((chunkNo + 1) * 4));
    if (chunkStart >= chunkEnd || chunkEnd > m_outlines.length())
        return nullptr;

    uint32_t chunkData = chunkStart;
    if (m_outlineVersion >= 7)
        chunkData += 4;

    if (chunkData + ((charNo + 1) * 4) > chunkEnd)
        return nullptr;

    uint32_t charOffset = readU32(outlines + chunkData + (charNo * 4));
    if (charOffset == 0 || chunkData + charOffset >= chunkEnd)
        return nullptr;

    return outlines + chunkData + charOffset;
}

bool RiscosFontFace::readGlyphPath(uint32_t sourceCode,
                                   GlyphMetrics& metrics,
                                   GlyphPath& path) const
{
    uint32_t chunkEndOffset = 0;
    const uint8_t* charStart = charData(sourceCode, chunkEndOffset);
    if (charStart == nullptr)
        return false;

    const uint8_t* outlines = m_outlines.data();
    const uint8_t* end = outlines + chunkEndOffset;
    if (charStart >= end)
        return false;

    uint8_t flags = *charStart++;
    if ((flags & CharFlag_Outline) == 0)
        return false;
    if ((flags & (CharFlag_Composite | CharFlag_Accent)) != 0)
        return false;

    CharReader reader(charStart, end, (flags & CharFlag_12BitCoords) != 0);

    int32_t x0;
    int32_t y0;
    int32_t width;
    int32_t height;
    if (!reader.getCoords(x0, y0) || !reader.getCoords(width, height))
        return false;

    metrics.advanceWidth = widthForCode(sourceCode);
    metrics.bbox.set(scaled(x0),
                     scaled(y0),
                     scaled(x0 + width),
                     scaled(y0 + height));

    bool pathOpen = false;
    for (;;) {
        uint8_t opByte;
        if (!reader.getByte(opByte))
            return false;

        switch (opByte & 3) {
        case 0:
            if (pathOpen && !path.closePath())
                return false;
            return true;

        case 1: {
            if (pathOpen && !path.closePath())
                return false;
            int32_t x;
            int32_t y;
            if (!reader.getCoords(x, y))
                return false;
            if (!path.moveTo(scaled(x), scaled(y)))
                return false;
            pathOpen = false;
            break;
        }

        case 2: {
            int32_t x;
            int32_t y;
            if (!reader.getCoords(x, y))
                return false;
            if (!path.lineTo(scaled(x), scaled(y)))
                return false;
            pathOpen = true;
            break;
        }

        case 3: {
            int32_t x1;
            int32_t y1;
            int32_t x2;
            int32_t y2;
            int32_t x3;
            int32_t y3;
            if (!reader.getCoords(x1, y1) ||
                !reader.getCoords(x2, y2) ||
                !reader.getCoords(x3, y3))
                return false;
            if (!path.curveTo(scaled(x1), scaled(y1),
                              scaled(x2), scaled(y2),
                              scaled(x3), scaled(y3)))
                return false;
            pathOpen = true;
            break;
        }
        }
    }
}

bool RiscosFontFace::addGlyphToSubset(uint32_t sourceCode,
                                      uint8_t subsetCode,
                                      const char* name,
                                      uint16_t sid,
                                      Subset& subset) const
{
    GlyphMetrics metrics;
    GlyphPath path;
    if (!readGlyphPath(sourceCode, metrics, path))
        return false;

    Glyph* glyph = subset.addGlyph(subsetCode, name, sid, metrics);
    if (glyph == nullptr)
        return false;

    for (uint32_t i = 0; i < path.count(); ++i) {
        const GlyphPathOp& op = path.op(i);
        switch (op.type) {
        case GlyphPathOp_MoveTo:
            if (!glyph->path().moveTo(op.p1.x, op.p1.y))
                return false;
            break;
        case GlyphPathOp_LineTo:
            if (!glyph->path().lineTo(op.p1.x, op.p1.y))
                return false;
            break;
        case GlyphPathOp_CurveTo:
            if (!glyph->path().curveTo(op.p1.x, op.p1.y,
                                       op.p2.x, op.p2.y,
                                       op.p3.x, op.p3.y))
                return false;
            break;
        case GlyphPathOp_ClosePath:
            if (!glyph->path().closePath())
                return false;
            break;
        }
    }

    return true;
}

bool RiscosFontFace::addBlankGlyphToSubset(uint32_t sourceCode,
                                           uint8_t subsetCode,
                                           const char* name,
                                           uint16_t sid,
                                           Subset& subset) const
{
    GlyphMetrics metrics;
    metrics.advanceWidth = widthForCode(sourceCode);
    metrics.bbox.set(0, 0, 0, 0);

    return subset.addGlyph(subsetCode, name, sid, metrics) != nullptr;
}

bool RiscosFontFace::addGlyphToCIDSubset(uint32_t sourceCode,
                                         uint16_t cid,
                                         uint32_t unicode,
                                         CIDSubset& subset) const
{
    GlyphMetrics metrics;
    GlyphPath path;
    if (!readGlyphPath(sourceCode, metrics, path))
        return false;

    Glyph* glyph = subset.addGlyph(cid, unicode, metrics);
    if (glyph == nullptr)
        return false;

    for (uint32_t i = 0; i < path.count(); ++i) {
        const GlyphPathOp& op = path.op(i);
        switch (op.type) {
        case GlyphPathOp_MoveTo:
            if (!glyph->path().moveTo(op.p1.x, op.p1.y))
                return false;
            break;
        case GlyphPathOp_LineTo:
            if (!glyph->path().lineTo(op.p1.x, op.p1.y))
                return false;
            break;
        case GlyphPathOp_CurveTo:
            if (!glyph->path().curveTo(op.p1.x, op.p1.y,
                                       op.p2.x, op.p2.y,
                                       op.p3.x, op.p3.y))
                return false;
            break;
        case GlyphPathOp_ClosePath:
            if (!glyph->path().closePath())
                return false;
            break;
        }
    }

    return true;
}

bool RiscosFontFace::addBlankGlyphToCIDSubset(uint32_t sourceCode,
                                              uint16_t cid,
                                              uint32_t unicode,
                                              CIDSubset& subset) const
{
    GlyphMetrics metrics;
    metrics.advanceWidth = widthForCode(sourceCode);
    metrics.bbox.set(0, 0, 0, 0);

    return subset.addGlyph(cid, unicode, metrics) != nullptr;
}

} // namespace PDFFont
