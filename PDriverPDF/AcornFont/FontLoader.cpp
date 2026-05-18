#include "Core/PDriver.h"

#include "FontLoader.h"

#include "FileReader.h"

#include "RLib/Font/Identifier.h"
#include "RLibX/Utils/Debug.h"

#ifdef __CC_NORCROFT
#include "swis.h"
#else
#include <stdlib.h>
#endif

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

    bool needsSeparator = directoryLength != 0 &&
                          directory[directoryLength - 1] != SEPARATOR;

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

#ifndef __CC_NORCROFT
static bool appendDirectoryComponent(char* out,
                                     uint32_t outSize,
                                     uint32_t& pos,
                                     const Utils::StringView& component)
{
    if (component.empty())
        return true;

    if (pos != 0 && out[pos - 1] != SEPARATOR) {
        if (pos + 1 >= outSize)
            return false;
        out[pos++] = SEPARATOR;
    }

    const char* ptr = component.data();
    const char* end = component.end();
    while (ptr < end) {
        char c = *ptr++;
        if (c == '.')
            c = SEPARATOR;
        if (pos + 1 >= outSize)
            return false;
        out[pos++] = c;
    }
    out[pos] = '\0';
    return true;
}

static bool resolveOutlineDirectory(const Font::Identifier& id,
                                    char* out,
                                    uint32_t outSize)
{
    const char* root = getenv("PDRIVERPDF_FONT_ROOT");
    if (root == nullptr)
        root = getenv("PDF_FONT_ROOT");
    if (root == nullptr)
        root = "Font:";

    Utils::StringView name = id.locateName();
    if (name.isNull())
        return false;

    uint32_t rootLength = (uint32_t)strlen(root);
    if (rootLength + 1 > outSize)
        return false;

    memcpy(out, root, rootLength);
    out[rootLength] = '\0';

    uint32_t pos = rootLength;

    return appendDirectoryComponent(out, outSize, pos, name);
}
#endif

#ifdef __CC_NORCROFT
static bool readFontPrefix(FontHandle font, char* out, uint32_t outSize)
{
    if (font == 0 || outSize == 0)
        return false;

    out[0] = '\0';
    char* end = out;
    uint32_t remaining = outSize;
    /* _INR(0, 2) | _OUTR(1, 2), written out to avoid a Norcroft warning. */
    const uint32_t regs = 0x60000007u;
    MyError err = _swix(Font_ReadFontPrefix,
                        regs,
                        font,
                        out,
                        outSize,
                        &end,
                        &remaining);
    if (err != nullptr)
        return false;

    if (end < out || end >= out + outSize)
        return false;

    out[outSize - 1] = '\0';
    return out[0] != '\0';
}
#else
static bool readFontPrefix(FontHandle font, char* out, uint32_t outSize)
{
    (void)font;
    (void)out;
    (void)outSize;
    return false;
}
#endif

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

static bool makeHostTypedLeaf(char* out, uint32_t outSize, const char* leaf)
{
#ifdef __CC_NORCROFT
    (void)out;
    (void)outSize;
    (void)leaf;
    return false;
#else
    uint32_t leafLength = (uint32_t)strlen(leaf);
    if (leafLength + 5 > outSize)
        return false;

    memcpy(out, leaf, leafLength);
    memcpy(out + leafLength, ",ff6", 5);
    return true;
#endif
}

static bool findExistingFile(char* path,
                             uint32_t pathSize,
                             const char* directory,
                             const char* leaf)
{
    char typedLeaf[32];
    if (makeHostTypedLeaf(typedLeaf, sizeof(typedLeaf), leaf) &&
        makePath(path, pathSize, directory, typedLeaf) &&
        fileExists(path))
        return true;

    return makePath(path, pathSize, directory, leaf) && fileExists(path);
}

static bool makeMetricLeaf(char* out, uint32_t outSize, uint32_t suffix)
{
    const char* format = suffix < 10 ? "IntMetric%u" : "IntMetri%u";
    int length = snprintf(out, outSize, format, (unsigned)suffix);
    return length >= 0 && (uint32_t)length < outSize;
}

static bool makeOutlineLeaf(char* out, uint32_t outSize, uint32_t suffix)
{
    int length = snprintf(out, outSize, "Outlines%u", (unsigned)suffix);
    return length >= 0 && (uint32_t)length < outSize;
}

static bool findFontFilePair(char* outlinePath,
                             uint32_t outlinePathSize,
                             char* metricPath,
                             uint32_t metricPathSize,
                             char* outlineLeaf,
                             uint32_t outlineLeafSize,
                             const char* directory,
                             const char* metricLeaf,
                             const char* candidateOutlineLeaf)
{
    if (!findExistingFile(metricPath, metricPathSize, directory, metricLeaf))
        return false;

    if (!findExistingFile(outlinePath,
                          outlinePathSize,
                          directory,
                          candidateOutlineLeaf))
        return false;

    return copyString(outlineLeaf, outlineLeafSize, candidateOutlineLeaf);
}

static bool findFontFiles(char* outlinePath,
                          uint32_t outlinePathSize,
                          char* metricPath,
                          uint32_t metricPathSize,
                          char* outlineLeaf,
                          uint32_t outlineLeafSize,
                          const char* directory)
{
    if (findFontFilePair(outlinePath,
                         outlinePathSize,
                         metricPath,
                         metricPathSize,
                         outlineLeaf,
                         outlineLeafSize,
                         directory,
                         "IntMetrics",
                         "Outlines"))
        return true;

    char metricLeaf[32];
    char candidateOutlineLeaf[32];
    if (!makeMetricLeaf(metricLeaf, sizeof(metricLeaf), 0) ||
        !makeOutlineLeaf(candidateOutlineLeaf, sizeof(candidateOutlineLeaf), 0))
        return false;

    if (findFontFilePair(outlinePath,
                         outlinePathSize,
                         metricPath,
                         metricPathSize,
                         outlineLeaf,
                         outlineLeafSize,
                         directory,
                         metricLeaf,
                         candidateOutlineLeaf))
        return true;

    for (uint32_t suffix = 1; suffix < 256; ++suffix) {
        if (!makeMetricLeaf(metricLeaf, sizeof(metricLeaf), suffix) ||
            !makeOutlineLeaf(candidateOutlineLeaf, sizeof(candidateOutlineLeaf), suffix))
            return false;

        if (findFontFilePair(outlinePath,
                             outlinePathSize,
                             metricPath,
                             metricPathSize,
                             outlineLeaf,
                             outlineLeafSize,
                             directory,
                             metricLeaf,
                             candidateOutlineLeaf))
            return true;
    }

    return false;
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
                      FontHandle font,
                      const Font::Identifier& identifier,
                      uint32_t encoding)
{
    char directory[768];
    if (readFontPrefix(font, directory, sizeof(directory)) &&
        load(result, directory, encoding))
        return true;

#ifndef __CC_NORCROFT
    return resolveOutlineDirectory(identifier, directory, sizeof(directory)) &&
           load(result, directory, encoding);
#else
    (void)identifier;
    return false;
#endif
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
    (void)encoding;

    char outlinePath[768];
    char metricPath[768];
    char outlineLeaf[32];
    if (!findFontFiles(outlinePath,
                       sizeof(outlinePath),
                       metricPath,
                       sizeof(metricPath),
                       outlineLeaf,
                       sizeof(outlineLeaf),
                       directory))
        return false;

    debugLog("[loadResolved] dir:%s leaf:%s", directory, outlineLeaf);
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
                                 depth))
            return false;
    }

    return result.metrics.load(metricPath);
}

bool FontLoader::loadAliasedOutlines(FontLoadResult& result,
                                     const char* directory,
                                     const char* aliasPath,
                                     const char* outlineLeaf,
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
            findExistingFile(outlinePath,
                             sizeof(outlinePath),
                             aliasDirectory,
                             outlineLeaf)) {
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
                                     outlineLeaf,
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
