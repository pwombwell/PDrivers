#ifndef COMMON_PRINTERFONTNAME_H
#define COMMON_PRINTERFONTNAME_H

#include "Core/PDriver.h"
#include "Core/FontNameMap.h"

// Norcroft won't let me do 'namespace Font { class Identifier; }'
#include "RLib/Font/Identifier.h"

struct FontNameMapEnumerationRecord;

// Maps RISC OS font *handles* to printer font names. Called from Font_Paint.
//
// This resolves and caches the printer font name for the given font handle.
// It currently uses an array for the font handles, reflecting Acorn's
// mapping table `FontNameEntry`. I've renamed it as I get so confused.
//
// The names can come from any FontNameMap list, which is usually populated by
// !Printers calling PDriver_MiscOp (for PostScript). If there is no match,
// it strips the name out from the font handle's FontIdentifier.
class FontHandleNameCache
{
public:
    FontHandleNameCache(FontNameMap& fontList);

    bool init();

    const Utils::String& lookup(FontHandle handle) const { return m_names[handle]; }
    const char* lookupText(FontHandle handle) const;

    void remember(FontHandle handle, const Utils::String& name) {
        m_names[handle] = name;
    }

    void forget(FontHandle handle) { m_names[handle].clear(); }
    void clear();

    Utils::String resolveForHandle(FontHandle handle,
                                           Font::Identifier identifier,
                                           bool verbose,
                                           FontNameEntry::Word resourceWord,
                                           FontNameEntry::Word declaredWord);

    // FIXME: Temporary - though maybe PS can use this...
    const Utils::String& resolveForHandlePDF(FontHandle handle,
                                           Font::Identifier identifier,
                                           FontNameEntry::Word resourceWord,
                                           FontNameEntry::Word declaredWord);

private:
    FontNameMap&    m_fontNameMap;
    Utils::String   m_defaultFont; // `defaultfont` = "Courier"
    Utils::String   m_nullFont;    // `NullString`  = "XXXX"

    // Array to map RISCOS font handles to PostScript font names.
    // XXXX This thing consumes a lot of space!  Replace it with a linked list or something.
    Utils::String   m_names[256];  // `FontNameEntry`
};

#endif
