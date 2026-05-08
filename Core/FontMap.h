#ifndef CORE_FONTBLOCK_H
#define CORE_FONTBLOCK_H

#include <stddef.h>

#include "CtrlString.h"

#include "RLibX/Font/Identifier.h"
#include "RLibX/Utils/List.h"

class CoreWS;

/* MiscOp add-font block. Used for RO font name to Postscript font mappings.
 * Quite distinct from PDriver_DeclareFont.
 *
 * The FontMapEntry is followed immediately by two variable-length strings:
 *  - RISC OS name (control-terminated on input, stored NUL-terminated)
 *  - alien name (stored NUL-terminated)
 *
 * This is modelled on the original asm code, and maintained for equivalence,
 * not because I think it's the right thing to do.
 */
class FontMapEntry {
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

    static FontMapEntry* create(const CtrlString& riscos,
                                const CtrlString& alien,
                                FontMapEntry::Word word);

    FontMapEntry* clone() const;
    static void operator delete(void* p);

    const char* riscos() const { return (const char *)this + sizeof(*this); }
    const char* alien() const { return m_alienName; }

    Word word() const { return m_word; }
    size_t size() const { return m_size; }

    bool matchesRiscosName(const CtrlString& riscosName) const;

    FontMapEntry* next() const { return m_next; }
    FontMapEntry* m_next;

private:
    static void* operator new(size_t objectSize, size_t totalSize);
    FontMapEntry(size_t size, Word flags);

private:
    size_t  m_size;
    Word    m_word;
    char*   m_alienName;
};

// Memory layout returned to caller by PDriver_MiscOp (2).
// On RISC OS 'Classic' this must be 12 bytes.
struct FontMapEnumerationRecord {
    const char*         riscosName;
    const char*         alienName;
    FontMapEntry::Word  word;
};

class FontMap : private Utils::List<FontMapEntry>
{
public:
    ~FontMap();

    FontMapEntry* head() const;

    FontMapEntry* findByRiscosName(const CtrlString& riscosName) const;
    const char* locateName(Font::Identifier identifier,
                           FontMapEntry::Word resourceWord) const;

    MyError addFont(const CtrlString& riscosName,
                    const CtrlString& alienName,
                    FontMapEntry::Word word,
                    FontMapEntry::AddFlag addFlags);

    void removeFonts();

    void enumerate(FontMapEnumerationRecord*& buffer,
                   uint32_t& size, uint32_t& handle) const;

    MyError duplicate(FontMap& globalList);
};

DEFINE_ENUM_BITWISE_OPERATORS(FontMapEntry::AddFlag);

#endif
