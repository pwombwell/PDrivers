#include "Core/PDriver.h"
#include "PrinterFontName.h"

#include "Core/FontNameMap.h"
#include "Core/OS.h"

#include "RLibX/Font/Identifier.h"

#include <string.h>

static const char defaultFont[] = "Courier";
static const char nullString[] = "XXXX";

PrinterFontNameEntry::PrinterFontNameEntry()
{
    clear();
}

void PrinterFontNameEntry::clear()
{
    memset(m_names, 0, sizeof(m_names));
}

// `font_paintchunk_scanlist`
PrinterFontResolution PrinterFontNameEntry::resolveForHandle(FontHandle handle,
                                                           Font::Identifier identifier,
                                                           bool verbose,
                                                           FontNameMap& fontList,
                                                           FontNameEntry::Word resourceWord,
                                                           FontNameEntry::Word declaredWord)
{
    // is it known?
    const char* name = lookup(handle);
    if (name) // yes, so just output it.
        return PrinterFontResolution(name, PrinterFontResolution::Source_Cache);

    // Font handle not known; we'll have to do a little more work.

    // If we're not using verbose prologue then go ahead and scan the list.
    if (verbose) {
        // Verbose prologue.  Skip past the \F (if present) and put a NUL over the next \ (if present).
        // We are working in the expansionbuffer (still pointed to by r1).
        // The font mapping scheme is NOT USED under verbose prologue!
        name = identifier.locateAndTerminateName();

        if (name == nullptr)
            name = PrinterFontName::defaultName();

        return PrinterFontResolution(name, PrinterFontResolution::Source_Verbose);
    }

    // Scan the fontlist for an exact match of the
    // font name found in expansionbuffer (identifier - actually on stack).
    // Output the corresponding foreign font name.

    // `font_paintchunk_scanlist`

    // equiv to SWI XPDriver_MiscOp.
    name = fontList.locateName(identifier, resourceWord);

    if (name == nullptr)
        name = PrinterFontName::defaultName(); // failure!

    // preserve next handle
    remember(handle, name);

    (void)fontList.addFont(name,
                           PrinterFontName::nullName(),
                           declaredWord,
                           FontNameEntry::AddFlag_None);

    return PrinterFontResolution(name, PrinterFontResolution::Source_Declared);
}

// FIXME: Temporary simplified PDF variant for no encodings.
PrinterFontResolution PrinterFontNameEntry::resolveForHandlePDF(FontHandle handle,
                                                           Font::Identifier identifier,
                                                           bool verbose,
                                                           FontNameMap& fontList,
                                                           FontNameEntry::Word resourceWord,
                                                           FontNameEntry::Word declaredWord)
{
    // is it known?
    const char* name = lookup(handle);
    if (name) // yes, so just output it.
        return PrinterFontResolution(name, PrinterFontResolution::Source_Cache);

    // Font handle not known; we'll have to do a little more work.

    // Scan the fontlist for a name-only match.
    // Output the corresponding foreign font name.

    name = fontList.locateNameNoEncoding(identifier, resourceWord);

    if (name == nullptr)
        name = PrinterFontName::defaultName(); // failure!

    // preserve next handle
    remember(handle, name);

    (void)fontList.addFont(name,
                           PrinterFontName::nullName(),
                           declaredWord,
                           FontNameEntry::AddFlag_None);

    return PrinterFontResolution(name, PrinterFontResolution::Source_Declared);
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
