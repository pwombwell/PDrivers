#include "Core/PDriver.h"
#include "PrinterFontName.h"

#include "Core/FontNameMap.h"
#include "Core/OS.h"

#include "RLib/Font/Identifier.h"
#include "RLibX/Utils/String.h"

#include <string.h>

static const char s_defaultFont[] = "Courier";
static const char s_nullFont[]    = "XXXX";

FontHandleNameCache::FontHandleNameCache(FontNameMap& fontNameMap)
    : m_fontNameMap(fontNameMap)
{
    clear();
}

bool
FontHandleNameCache::init()
{
    if (!m_defaultFont.init(s_defaultFont) || !m_nullFont.init(s_nullFont))
        return false;

    return true;
}

void FontHandleNameCache::clear()
{
    for (uint32_t i = 0; i < 256; ++i)
        m_names[i].clear();
}

const char* FontHandleNameCache::lookupText(FontHandle handle) const
{
    const Utils::String& name = lookup(handle);
    return name.isNull() ? nullptr : name.text();
}

// `font_paintchunk_text` - Resolve the output name when the font changes.
Utils::String FontHandleNameCache::resolveForHandle(FontHandle handle,
                                                           Font::Identifier identifier,
                                                           bool verbose,
                                                           FontNameEntry::Word resourceWord,
                                                           FontNameEntry::Word declaredWord)
{
    // See whether this font handle already has an output name.
    const Utils::String& name = lookup(handle);
    if (!name.isNull())
        return name;

    if (verbose) {
        // Verbose prologue uses the name component of the identifier directly.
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

    // `font_paintchunk_scanlist` - Look up the corresponding foreign font name.
    const Utils::String* mapped = m_fontNameMap.locateName(identifier, resourceWord);

    if (mapped == nullptr)
        mapped = &m_defaultFont; // Use Courier if there is no match.

    // Cache the result by font handle for future lookups.
    remember(handle, *mapped);

    // Add the resolved name to the document fonts list for the PostScript prologue.
    // This can safely be called more than once for the same name.
    (void)m_fontNameMap.addFont(*mapped,
                           m_nullFont, // no particular "foreign" name
                           declaredWord,
                           FontNameEntry::AddFlag_None);

    return *mapped;
}

// FIXME: Temporary simplified PDF variant for no encodings.
const Utils::String& FontHandleNameCache::resolveForHandlePDF(FontHandle handle,
                                                           Font::Identifier identifier,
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

    const String* mapped = m_fontNameMap.locateNameNoEncoding(identifier, resourceWord);

    if (mapped == nullptr)
        mapped = &m_defaultFont; // failure! Store "Courier" in the slot.

    // preserve next handle
    remember(handle, *mapped);

    (void)m_fontNameMap.addFont(*mapped,
                           m_nullFont, // no particular "foreign" name
                           declaredWord,
                           FontNameEntry::AddFlag_None);

    return *mapped;
}
