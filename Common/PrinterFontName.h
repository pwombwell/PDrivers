#ifndef COMMON_PRINTERFONTNAME_H
#define COMMON_PRINTERFONTNAME_H

#include "Core/PDriver.h"
#include "Core/FontNameMap.h"

// Norcroft won't let me do 'namespace Font { class Identifier; }'
#include "RLib/Font/Identifier.h"

struct FontNameMapEnumerationRecord;

// Cache RISC OS font *handles* to printer font names. Called from Font_Paint.
//
// This caches the font name against a given font handle for quick lookup.
// The names can come from any FontNameMap list, populated by MiscOp, otherwise
// it strips the name out from the font handle's FontIdentifier.
class PrinterFontNameEntry
{
public:
    PrinterFontNameEntry();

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
                                           FontNameMap& fontList,
                                           FontNameEntry::Word resourceWord,
                                           FontNameEntry::Word declaredWord);

    // FIXME: Temporary - though maybe PS can use this...
    const Utils::String& resolveForHandlePDF(FontHandle handle,
                                           Font::Identifier identifier,
                                           FontNameMap& fontList,
                                           FontNameEntry::Word resourceWord,
                                           FontNameEntry::Word declaredWord);

private:
    Utils::String m_defaultFont; // "Courier".
    Utils::String m_nullFont;    // "XXXX".

    // Array to map RISCOS font handles to PostScript font names.
    // XXXX This thing consumes a lot of space!  Replace it with a linked list or something.
    Utils::String m_names[256];
};

#endif
