#include "Core/PDriver.h"
#include "PrinterFontName.h"

#include "Core/FontNameMap.h"
#include "Core/OS.h"

#include "RLib/Font/Identifier.h"
#include "RLibX/Utils/String.h"

#include <string.h>

static const char s_defaultFont[] = "Courier";
static const char s_nullFont[]    = "XXXX";      // s'what the arm used.

PrinterFontNameEntry::PrinterFontNameEntry()
{
    clear();
}

bool
PrinterFontNameEntry::init()
{
    if (!m_defaultFont.init(s_defaultFont) || !m_nullFont.init(s_nullFont))
        return false;

    return true;
}

void PrinterFontNameEntry::clear()
{
    for (uint32_t i = 0; i < 256; ++i)
        m_names[i].clear();
}

const char* PrinterFontNameEntry::lookupText(FontHandle handle) const
{
    const Utils::String& name = lookup(handle);
    return name.isNull() ? nullptr : name.text();
}

// `font_paintchunk_text` after BEQ `font_paintchunk_fontunchanged`
Utils::String PrinterFontNameEntry::resolveForHandle(FontHandle handle,
                                                           Font::Identifier identifier,
                                                           bool verbose,
                                                           FontNameMap& fontList,
                                                           FontNameEntry::Word resourceWord,
                                                           FontNameEntry::Word declaredWord)
{
    // Do a quick lookup of handle to name, if we've resolved this previously.
    const Utils::String& name = lookup(handle);
    if (!name.isNull()) // yes, so just output it.
        return name;

    // Font handle not known; we'll have to do a little more work.

    // If we're not using verbose prologue then go ahead and scan the list.
    if (verbose) {
        // Verbose prologue.  Use the name component in the expansionbuffer (still pointed to by r1).
        // [ie. substring within Font::Identifier]
        // The font mapping scheme is NOT USED under verbose prologue!
        Utils::StringView locatedName = identifier.locateName();
        if (!locatedName.empty()) {
            Utils::String verboseName;
            // This could OOM - we could return a bool and pass the string
            // as an arg, or temporarily just accept we're doomed anyway so a
            // mismatch in font mapping isn't going to hurt us... FIXME: TODO.
            (void)verboseName.init(locatedName);

            return verboseName;
        }

        return m_defaultFont; // use Courier
    }

    // Scan the fontlist for an exact match of the
    // font name found in expansionbuffer (identifier - actually on stack).
    // Output any corresponding foreign font name.

    // `font_paintchunk_scanlist`

    // equiv to SWI XPDriver_MiscOp.

    // Look up using 'resourceWord' to find in declared font mappings.
    const Utils::String* mapped = fontList.locateName(identifier, resourceWord);

    if (mapped == nullptr)
        mapped = &m_defaultFont; // failure! Store "Courier" in the slot.

    // Record the result for quick lookup if wanted in future.
    remember(handle, *mapped);

    // Store in the same list, but with 'declaredWord', so the document
    // knows which have been used. This reflects the ARM code, but two lists
    // are probably a more sensible idea.
    // This is used in the PostScript prologue.

    // Now add the font to the document fonts list.  This can safely be called
    // multiple times.  The "local" (sic) name is in r1.  The SWI preserves registers.
    //
    // Record the resolved output font as used by the document.  The original
    // driver did this after mapping too: the cache maps handle -> output name,
    // while the document font list tracks names that must be available in the
    // generated prologue/resources.  Duplicate AddFont calls are harmless.
    (void)fontList.addFont(*mapped,
                           m_nullFont, // no particular "foreign" name
                           declaredWord,
                           FontNameEntry::AddFlag_None);

    return *mapped;
}

// FIXME: Temporary simplified PDF variant for no encodings.
const Utils::String& PrinterFontNameEntry::resolveForHandlePDF(FontHandle handle,
                                                           Font::Identifier identifier,
                                                           FontNameMap& fontList,
                                                           FontNameEntry::Word resourceWord,
                                                           FontNameEntry::Word declaredWord)
{
    // Do a quick lookup of handle to name, if we've resolved this previously.
    const Utils::String& name = lookup(handle);
    if (!name.empty()) // yes, so just output it.
        return name;

    // Font handle not known; we'll have to do a little more work.

    // Scan the fontlist for a name-only match.
    // Output any corresponding foreign font name.

    const String* mapped = fontList.locateNameNoEncoding(identifier, resourceWord);

    if (mapped == nullptr)
        mapped = &m_defaultFont; // failure! Store "Courier" in the slot.

    // preserve next handle
    remember(handle, *mapped);

    (void)fontList.addFont(*mapped,
                           m_nullFont, // no particular "foreign" name
                           declaredWord,
                           FontNameEntry::AddFlag_None);

    return *mapped;
}
