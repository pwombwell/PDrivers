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
// MiscOp AddFont block - quite distinct from PDriver_DeclareFont.
//
// The FontNameEntry is followed immediately by two variable-length strings:
//  - RISC OS name (control-terminated on input, stored NUL-terminated)
//  - alien name (stored NUL-terminated)
//
// This is modelled on the original asm code, and maintained for equivalence,
// not because I think it's the right thing to do.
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

    static FontNameEntry* create(const Utils::CtrlStringView& riscos,
                                 const Utils::CtrlStringView& alien,
                                 FontNameEntry::Word word);

    FontNameEntry* clone() const;
    static void operator delete(void* p);

    const char* riscos() const { return (const char *)this + sizeof(*this); }
    const char* alien() const { return m_alienName; }

    Word word() const { return m_word; }
    size_t size() const { return m_size; }

    bool matchesRiscosName(const Utils::CtrlStringView& riscosName) const;

    FontNameEntry* next() const { return m_next; }
    FontNameEntry* m_next;

private:
    static void* operator new(size_t objectSize, size_t totalSize);
    FontNameEntry(size_t size, Word flags);

private:
    size_t  m_size;
    Word    m_word;
    char*   m_alienName;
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

    FontNameEntry* findByRiscosName(const Utils::CtrlStringView& riscosName) const;
    const char* locateName(Font::Identifier identifier,
                           FontNameEntry::Word resourceWord) const;

    const char* locateNameNoEncoding(Font::Identifier identifier,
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
