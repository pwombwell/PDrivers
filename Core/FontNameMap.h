#ifndef CORE_FONTBLOCK_H
#define CORE_FONTBLOCK_H

#include <stddef.h>

#include "PDriver.h"

#include "RLib/Font/Identifier.h"
#include "RLibX/Utils/CtrlStringView.h"
#include "RLibX/Utils/List.h"

class CoreWS;

// RISC OS font name to Postscript font name mappings.
//
// MiscOp AddFont block - not to be confused with PDriver_DeclareFont.
//
// The FontNameEntry contains two strings:
//  - RISC OS name (control-terminated on input)
//  - alien name
//
// This original asm code would store this struct and both names in one
// memory block, which is more efficient but much more faff.
class FontNameEntry {
public:
    // Opaque "flags" word passed in/out by MiscOp 0 (add) and 2 (enumerate).
    // The Printer Driver core code doesn't interpret the value, it just
    // stores and returns the word it is given.
    //
    // Acorn documented it in the PRM as a flags word, but their only pdriver
    // that uses the font block list is PDriverPS, and both that and !Printers
    // (SupportPS) interpret the word as a Postscript resource type.
    //
    // Since that clashes with the documented flags, this enum is empty
    // and considered opaque. PDrivers are free to interpret it how they wish.
    enum Word /* uint32_t */ {
        ForceToWord = 0x7fffffff
    };

    // For MiscOp addFont.
    enum AddFlag {
        AddFlag_None              = 0,
        AddFlag_OverwriteExisting = 1u<<0
    };

    // `selectjob_copyfontsloop`
    FontNameEntry(const FontNameEntry& rhs)
        : m_riscos(rhs.m_riscos)
        , m_alien(rhs.m_alien)
        , m_word(rhs.m_word)
    {}

    static FontNameEntry* create(const Utils::CtrlStringView& riscos,
                                 const Utils::CtrlStringView& alien,
                                 FontNameEntry::Word word);

    FontNameEntry* clone() const;

    const Utils::String& riscos() const { return m_riscos; }
    const Utils::String& alien() const { return m_alien; }

    Word word() const { return m_word; }

    bool matches(const Utils::CtrlStringView& riscos) const;

    FontNameEntry* next() const { return m_next; }
    FontNameEntry* m_next; // norcroft won't let me friend m_next with the List.

private:
    FontNameEntry(const String& riscos, const String& alien, Word word)
        : m_riscos(riscos)
        , m_alien(alien)
        , m_word(word)
    {}

private:
    String  m_riscos;
    String  m_alien;
    Word    m_word;
};

// Memory layout returned to caller by PDriver_MiscOp (2).
// On RISC OS 'Classic' this must be 12 bytes.
struct FontNameMapEnumerationRecord {
    const char*         riscosName;
    const char*         alienName;
    FontNameEntry::Word word;
};
ASSERT_RISCOS_BYTES(FontNameMapEnumerationRecord, 12);
ASSERT_RISCOS_WORDS(FontNameMapEnumerationRecord, 3);

class FontNameMap : private Utils::List<FontNameEntry>
{
public:
    ~FontNameMap();

    FontNameEntry* head() const;

    FontNameEntry* find(const Utils::CtrlStringView& riscosName) const;
    String locateName(const Font::Identifier& identifier,
                      FontNameEntry::Word resourceWord) const;

    String locateNameNoEncoding(const Font::Identifier& identifier,
                                FontNameEntry::Word resourceWord) const;

    MyError addFont(const Utils::CtrlStringView& riscosName,
                    const Utils::CtrlStringView& alienName,
                    FontNameEntry::Word word,
                    FontNameEntry::AddFlag addFlags);

    void removeFonts();

    void enumerate(FontNameMapEnumerationRecord*& buffer,
                   uint32_t& size, uint32_t& handle) const;

    MyError duplicate(FontNameMap& globalList);
};

DEFINE_ENUM_BITWISE_OPERATORS(FontNameEntry::AddFlag);

#endif
