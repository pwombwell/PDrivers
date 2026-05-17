#include "Core/PDriver.h"

#include "FontLoader.h"

#include "FileReader.h"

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

static bool fileExists(const char* path)
{
    FileReader file;
    return file.open(path);
}

static bool fileStartsWithFontTag(const char* path)
{
    FileReader file;
    char tag[4];

    return file.open(path) &&
           file.readAt(0, tag, sizeof(tag)) &&
           memcmp(tag, "FONT", sizeof(tag)) == 0;
}

static bool readAliasText(const char* path, char* aliasText, uint32_t aliasTextSize)
{
    if (aliasTextSize == 0)
        return false;

    FileReader file;
    if (!file.open(path))
        return false;

    uint32_t aliasLength = 0;
    while (aliasLength + 1 < aliasTextSize && aliasLength < file.length()) {
        uint8_t byte;
        if (!file.read(&byte, 1))
            return false;
        if (byte < 32)
            break;

        aliasText[aliasLength++] = (char)byte;
    }

    aliasText[aliasLength] = '\0';
    return true;
}

static bool findFirstExisting(char* path,
                              uint32_t pathSize,
                              const char* directory,
                              const char* leaf1,
                              const char* leaf2,
                              const char* leaf3,
                              const char* leaf4)
{
    if (makePath(path, pathSize, directory, leaf1) && fileExists(path))
        return true;

    if (makePath(path, pathSize, directory, leaf2) && fileExists(path))
        return true;

    if (makePath(path, pathSize, directory, leaf3) && fileExists(path))
        return true;

    return makePath(path, pathSize, directory, leaf4) && fileExists(path);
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
    char outlinePath[768];
    if (!findFirstExisting(outlinePath,
                           sizeof(outlinePath),
                           directory,
                           outlineLeaf,
                           "Outlines,ff6",
                           outlineLeafNoType,
                           "Outlines"))
        return false;

    if (fileStartsWithFontTag(outlinePath)) {
        if (!result.outlines.load(outlinePath))
            return false;

        if (!copyString(result.resolvedDirectory,
                        sizeof(result.resolvedDirectory),
                        directory))
            return false;
    } else {
        if (!loadAliasedOutlines(result,
                                 directory,
                                 outlinePath,
                                 outlineLeaf,
                                 "Outlines,ff6",
                                 outlineLeafNoType,
                                 "Outlines",
                                 depth))
            return false;
    }

    char metricPath[768];
    return findFirstExisting(metricPath,
                             sizeof(metricPath),
                             directory,
                             metricLeaf,
                             "IntMetrics,ff6",
                             metricLeafNoType,
                             "IntMetrics") &&
           result.metrics.load(metricPath);
}

bool FontLoader::loadAliasedOutlines(FontLoadResult& result,
                                     const char* directory,
                                     const char* aliasPath,
                                     const char* leaf1,
                                     const char* leaf2,
                                     const char* leaf3,
                                     const char* leaf4,
                                     uint32_t depth)
{
    if (depth >= 4)
        return false;

    char aliasText[512];
    if (!readAliasText(aliasPath, aliasText, sizeof(aliasText)))
        return false;

    uint32_t aliasLength = (uint32_t)strlen(aliasText);
    Utils::StringView aliasTextView(aliasText, aliasLength);
    Font::Identifier aliasId(aliasTextView);
    Utils::StringView aliasName = aliasId.locateName();
    if (aliasName.isNull())
        return false;

    char aliasDirectory[768];
    uint32_t prefixLength = (uint32_t)strlen(directory);

    for (;;) {
        char outlinePath[768];
        if (makeAliasDirectory(aliasDirectory,
                               sizeof(aliasDirectory),
                               directory,
                               prefixLength,
                               aliasName) &&
            findFirstExisting(outlinePath,
                              sizeof(outlinePath),
                              aliasDirectory,
                              leaf1,
                              leaf2,
                              leaf3,
                              leaf4)) {
            if (fileStartsWithFontTag(outlinePath)) {
                if (!result.outlines.load(outlinePath))
                    return false;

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
                                     outlinePath,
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
