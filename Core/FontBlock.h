#ifndef CORE_FONTBLOCK_H
#define CORE_FONTBLOCK_H

#include "CtrlString.h"

#include "RLibX/Utils/List.h"

class CoreWS;

enum FontBlockWord /* uint32_t */ {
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
    ForceToWord = 0x7fffffff
};

enum FontBlockAddFlag {
    FontBlockAddFlag_None              = 0,
    FontBlockAddFlag_OverwriteExisting = 1u<<0
};
DEFINE_ENUM_BITWISE_OPERATORS(FontBlockAddFlag);

/* MiscOp add-font block header.
 * The FontBlock is followed immediately by two variable-length strings:
 *  - RISC OS name (control-terminated on input, stored NUL-terminated)
 *  - alien name (stored NUL-terminated)
 */
class FontBlock {
public:
    static FontBlock* create(CtrlString riscos,
                             CtrlString alien,
                             FontBlockWord word);

    FontBlock* clone() const;

    const char* riscos() const { return (const char *)this + sizeof(*this); }
    const char* alien() const { return m_alienName; }

    FontBlockWord word() const { return m_word; }
    uint32_t size() const { return m_size; }

    bool matchesRiscosName(CtrlString riscosName) const;

    FontBlock* next() const { return m_next; }
    FontBlock* m_next;

private:
    static FontBlock* create(size_t size, FontBlockWord flags);

private:
    uint32_t        m_size;
    FontBlockWord   m_word;
    char*           m_alienName;
};

struct FontBlockEnumerationRecord {
    const char*     riscosName;
    const char*     alienName;
    FontBlockWord   word;
};

struct FontBlockAddRequest {
    CtrlString          riscosName;
    CtrlString          alienName;
    FontBlockWord       word;
    FontBlockAddFlag    addFlags;
};

struct FontBlockEnumeration {
    FontBlockEnumerationRecord* buffer;
    uint32_t                    remainingSize;
    uint32_t                    handle;
};

class FontBlockList : public Utils::List<FontBlock>
{
public:
    FontBlock* findByRiscosName(CtrlString riscosName) const;
    MyError addFont(CoreWS& ws, const FontBlockAddRequest& request);
    void enumerate(FontBlockEnumeration& enumeration) const;
};

#endif
