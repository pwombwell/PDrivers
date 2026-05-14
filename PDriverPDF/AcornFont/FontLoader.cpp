#include "Core/PDriver.h"

#include "FontLoader.h"

#include "RLib/Font/Identifier.h"
#include "RLibX/Utils/Debug.h"

#include <stdio.h>
#include <string.h>

#ifdef __CC_NORCROFT
#define SEPARATOR '.'
#else
#define SEPARATOR '/'
#endif

namespace AcornFont {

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

FontLoadResult::FontLoadResult()
    : outlines()
    , metrics()
    , transformUsed(false)
    , transform(Font::FindTransform::identity())
{
    resolvedDirectory[0] = '\0';
}

bool FontLoader::load(FontLoadResult& result,
                            const char* directory,
                            uint32_t encoding)
{
    result.transformUsed = false;
    result.transform = Font::FindTransform::identity();
    result.resolvedDirectory[0] = '\0';

    return loadResolved(result, directory, encoding, 0);
}

bool FontLoader::loadFirstExisting(FileBuffer& buffer,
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

bool FontLoader::loadResolved(FontLoadResult& result,
                                    const char* directory,
                                    uint32_t encoding,
                                    uint32_t depth)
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
    if (!loadFirstExisting(result.outlines,
                           directory,
                           outlineLeaf,
                           "Outlines,ff6",
                           outlineLeafNoType,
                           "Outlines"))
        return false;
    if (result.outlines.length() < 4 ||
        memcmp(result.outlines.data(), "FONT", 4) != 0) {
        if (!loadAliasedOutlines(result,
                                 directory,
                                 outlineLeaf,
                                 "Outlines,ff6",
                                 outlineLeafNoType,
                                 "Outlines",
                                 depth))
            return false;
    } else {
        if (!copyString(result.resolvedDirectory,
                        sizeof(result.resolvedDirectory),
                        directory))
            return false;
    }

    return loadFirstExisting(result.metrics,
                             directory,
                             metricLeaf,
                             "IntMetrics,ff6",
                             metricLeafNoType,
                             "IntMetrics");
}

bool FontLoader::loadAliasedOutlines(FontLoadResult& result,
                                           const char* directory,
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
    const uint8_t* aliasData = result.outlines.data();
    while (aliasLength + 1 < sizeof(aliasText) &&
           aliasLength < result.outlines.length() &&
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
            loadFirstExisting(result.outlines,
                              aliasDirectory,
                              leaf1,
                              leaf2,
                              leaf3,
                              leaf4)) {
            if (result.outlines.length() >= 4 &&
                memcmp(result.outlines.data(), "FONT", 4) == 0) {
                if (!copyString(result.resolvedDirectory,
                                sizeof(result.resolvedDirectory),
                                aliasDirectory))
                    return false;

                Font::FindTransform matrix;
                if (aliasId.parseMatrix(matrix)) {
                    result.transform.append(matrix);
                    result.transformUsed = !result.transform.isIdentity();
                }

                return true;
            }

            if (!loadAliasedOutlines(result,
                                     aliasDirectory,
                                     leaf1,
                                     leaf2,
                                     leaf3,
                                     leaf4,
                                     depth + 1))
                return false;

            Font::FindTransform matrix;
            if (aliasId.parseMatrix(matrix)) {
                result.transform.append(matrix);
                result.transformUsed = !result.transform.isIdentity();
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

} // namespace AcornFont
