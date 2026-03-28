#include "Core/PDriver.h"
#include "PrinterFontName.h"

#include "Core/FontBlock.h"
#include "Core/OS.h"

#include "RLibX/Font/Identifier.h"

#include <string.h>

static const char defaultFont[] = "Courier";
static const char nullString[] = "XXXX";

PrinterFontMapping::PrinterFontMapping()
{
    clear();
}

void PrinterFontMapping::clear()
{
    memset(m_names, 0, sizeof(m_names));
}

uint8_t PrinterFontName::lowercaseAscii(char c)
{
    if (c >= 'A' && c <= 'Z')
        return c + ('a' - 'A');

    return c;
}

const char* PrinterFontName::defaultName()
{
    return defaultFont;
}

const char* PrinterFontName::nullName()
{
    return nullString;
}

const char* PrinterFontName::locateOrDefault(const char* fontDefinition)
{
    const char* name = Font::Identifier(fontDefinition).locateName();
    if (name == nullptr)
        return defaultName();

    return name;
}

const char* PrinterFontName::locateVerboseOrDefault(char* fontDefinition)
{
    char* name = (char*)locateOrDefault(fontDefinition);
    if (name == defaultName())
        return name;

    while (*name != '\0' && *name != '\\')
        ++name;

    *name = '\0';
    return locateOrDefault(fontDefinition);
}

const char* PrinterFontName::resolveDeclaredOrDefault(const char* fontDefinition,
                                                      uint32_t desiredFlags,
                                                      FontBlockEnumerationRecord& enumRecord)
{
    uint32_t handleState = 0;
    uint32_t flagsState = 0;
    bool first = true;

    for (;;) {
        if (!first && handleState == 0)
            break;

        first = false;

        uint32_t size = sizeof(FontBlockEnumerationRecord);
        MyError err = XPDriver_MiscOp(2, &enumRecord,
                                               &size,
                                               &handleState,
                                               &flagsState);
        if (err != nullptr || size != 0)
            break;

        if (enumRecord.flags != desiredFlags)
            continue;

        const char* local = (const char*)(uintptr_t)enumRecord.riscosName;
        if (Font::Identifier(local).compareByNameEncodingMatrix(Font::Identifier(fontDefinition)) != 0)
            continue;

        return (const char*)(uintptr_t)enumRecord.alienName;
    }

    return defaultName();
}

PrinterFontResolution PrinterFontName::resolveForHandle(FontHandle handle,
                                                        char* fontDefinition,
                                                        bool verbose,
                                                        PrinterFontMapping& mapping,
                                                        FontBlockEnumerationRecord& enumRecord,
                                                        uint32_t resourceFlags,
                                                        uint32_t declaredFlags)
{
    PrinterFontResolution resolution;

    const char* mappedName = mapping.lookup(handle);
    if (mappedName != nullptr) {
        resolution.m_name = mappedName;
        resolution.m_source = PrinterFontResolution::Source_Cache;
        return resolution;
    }

    if (verbose) {
        resolution.m_name = locateVerboseOrDefault(fontDefinition);
        resolution.m_source = PrinterFontResolution::Source_Verbose;
        return resolution;
    }

    resolution.m_name = resolveDeclaredOrDefault(fontDefinition,
                                                 resourceFlags,
                                                 enumRecord);
    resolution.m_source = PrinterFontResolution::Source_Declared;

    mapping.remember(handle, resolution.m_name);
    (void)noteDeclared(resolution.m_name, declaredFlags);
    return resolution;
}

MyError PrinterFontName::noteDeclared(const char* alienName,
                                               uint32_t flags)
{
    uint32_t riscosName = (uint32_t)(uintptr_t)nullName();
    uint32_t miscFlags = flags;
    uint32_t reserved = 0;
    return XPDriver_MiscOp(0, (void*)alienName,
                           &riscosName,
                           &miscFlags,
                           &reserved);
}

bool PrinterFontName::equalsIgnoreCase(const char* lhs, const char* rhs)
{
    if (lhs == nullptr || rhs == nullptr)
        return false;

    while (*lhs != '\0' && *rhs != '\0') {
        uint8_t left = lowercaseAscii(*lhs++);
        uint8_t right = lowercaseAscii(*rhs++);
        if (left != right)
            return false;
    }

    return *lhs == '\0' && *rhs == '\0';
}

bool PrinterFontName::containsIgnoreCase(const char* text, const char* needle)
{
    if (text == nullptr || needle == nullptr || *needle == '\0')
        return false;

    for (const char* haystack = text; *haystack != '\0'; ++haystack) {
        const char* lhs = haystack;
        const char* rhs = needle;
        while (*lhs != '\0' && *rhs != '\0') {
            uint8_t left = lowercaseAscii(*lhs++);
            uint8_t right = lowercaseAscii(*rhs++);
            if (left != right)
                break;
        }

        if (*rhs == '\0')
            return true;
    }

    return false;
}

bool PrinterFontName::startsIgnoreCase(const char* text, const char* prefix)
{
    if (text == nullptr || prefix == nullptr)
        return false;

    while (*prefix != '\0') {
        uint8_t lhs = lowercaseAscii(*text++);
        uint8_t rhs = lowercaseAscii(*prefix++);
        if (lhs != rhs)
            return false;
    }

    return true;
}

bool PrinterFontName::isPdfSymbolic(const char* name)
{
    return equalsIgnoreCase(name, "Symbol") ||
           equalsIgnoreCase(name, "ZapfDingbats");
}

const char* PrinterFontName::trimName(const char* name, char* buffer, size_t size)
{
    if (name == nullptr || size == 0)
        return defaultName();

    size_t out = 0;
    if (*name == '/')
        ++name;

    while ((unsigned char)*name >= 32 && *name != '\\' && out + 1 < size) {
        char c = *name++;
        if (c == '*')
            continue;

        buffer[out++] = c;
    }

    buffer[out] = '\0';
    if (out == 0)
        return defaultName();

    return buffer;
}

const char* PrinterFontName::mapToPdfBase14(const char* name, bool* symbolicOut)
{
    bool bold = containsIgnoreCase(name, "bold") ||
                containsIgnoreCase(name, "demi");
    bool italic = containsIgnoreCase(name, "italic") ||
                  containsIgnoreCase(name, "oblique") ||
                  containsIgnoreCase(name, "slanted");

    if (startsIgnoreCase(name, "Trinity") ||
        startsIgnoreCase(name, "Times")) {
        if (bold && italic)
            return "Times-BoldItalic";
        if (bold)
            return "Times-Bold";
        if (italic)
            return "Times-Italic";
        return "Times-Roman";
    }

    if (startsIgnoreCase(name, "Homerton") ||
        startsIgnoreCase(name, "Helvetica")) {
        if (bold && italic)
            return "Helvetica-BoldOblique";
        if (bold)
            return "Helvetica-Bold";
        if (italic)
            return "Helvetica-Oblique";
        return "Helvetica";
    }

    if (startsIgnoreCase(name, "Corpus") ||
        startsIgnoreCase(name, "Courier")) {
        if (bold && italic)
            return "Courier-BoldOblique";
        if (bold)
            return "Courier-Bold";
        if (italic)
            return "Courier-Oblique";
        return "Courier";
    }

    if (startsIgnoreCase(name, "Selwyn") ||
        startsIgnoreCase(name, "ZapfDingbats")) {
        if (symbolicOut != nullptr)
            *symbolicOut = true;

        return "ZapfDingbats";
    }

    if (startsIgnoreCase(name, "Sidney") ||
        startsIgnoreCase(name, "Symbol")) {
        if (symbolicOut != nullptr)
            *symbolicOut = true;

        return "Symbol";
    }

    return name;
}
