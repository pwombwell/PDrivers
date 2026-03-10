#ifndef CORE_FONTBLOCK_H
#define CORE_FONTBLOCK_H

#include "CtrlString.h"

#include "RLib/List.h"

class CoreWS;

class FontBlockResourceFlags {
public:
    enum Bit {
        Bit_Resident = 1u << 0,
        Bit_DownloadAtJobStart = 1u << 1,
        Bit_Downloaded = 1u << 2
    };

    FontBlockResourceFlags() : m_bits(0) {}
    FontBlockResourceFlags(uint32_t bits) : m_bits(bits) {}

    uint32_t bits() const { return m_bits; }
    bool contains(Bit bit) const { return (m_bits & bit) != 0; }

private:
    uint32_t m_bits;
};

class FontBlockAddFlags {
public:
    enum Bit {
        Bit_OverwriteExisting = 1u << 0
    };

    FontBlockAddFlags() : m_bits(0) {}
    FontBlockAddFlags(uint32_t bits) : m_bits(bits) {}

    bool contains(Bit bit) const { return (m_bits & bit) != 0; }

private:
    uint32_t m_bits;
};

/* MiscOp add-font block header.
 * Followed immediately by two variable-length strings:
 *  - RISC OS name (control-terminated on input, stored NUL-terminated)
 *  - alien name (stored NUL-terminated)
 */
class FontBlock {
public:
    static _kernel_oserror* create(CtrlString riscos,
                                   CtrlString alien,
                                   FontBlockResourceFlags flags,
                                   FontBlock*& newBlock);

    _kernel_oserror* copy(FontBlock*& newBlock) const;

    const char* riscos() const { return (const char *)this + sizeof(*this); }
    const char* alien() const { return m_alienName; }

    FontBlockResourceFlags flags() const { return m_flags; }
    uint32_t rawFlags() const { return m_flags.bits(); }
    uint32_t size() const { return m_size; }

    bool matchesRiscosName(CtrlString riscosName) const;

    FontBlock* next() const { return m_next; }
    FontBlock* m_next;

private:
    uint32_t                m_size;
    FontBlockResourceFlags  m_flags;
    char*                   m_alienName;
};

struct FontBlockEnumerationRecord {
    uint32_t riscosName;
    uint32_t alienName;
    uint32_t flags;
};

struct FontBlockAddRequest {
    CtrlString              riscosName;
    CtrlString              alienName;
    FontBlockResourceFlags  resourceFlags;
    FontBlockAddFlags       addFlags;
};

struct FontBlockEnumeration {
    FontBlockEnumerationRecord* buffer;
    uint32_t                    remainingSize;
    uint32_t                    handle;
};

class FontBlockList : public List<FontBlock>
{
public:
    FontBlock* findByRiscosName(CtrlString riscosName) const;
    _kernel_oserror* addFont(CoreWS& ws, const FontBlockAddRequest& request);
    void enumerate(FontBlockEnumeration& enumeration) const;
};

#endif
