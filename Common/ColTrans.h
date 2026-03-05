#pragma once

#include "Core/ColTrans.h"

#include "RLib/Sprite.h"

class PDriverVWorkspace;

struct SpriteState {
    Size clip;              // Origin part stored in workspace - could move here?
    Sprite::Info info;

    const Sprite::Palette palette; // Used in preference to colourtrans table.
    const ColourTransBlock* table; // Only used if palette == nullptr.
};

// Fake a 3-word ColourTrans 32K block. This is for internal use only
// (obviously printer drivers count as internal use).
//
// From the ColourTrans source code:
//     12 byte output buffer for {"32K.", table pointer, "32K."}
//                            or {"32K+", table pointer, "32K+"}
struct ColourTransBlock32K : ColourTransBlock {
    struct Header32kPlus; // unhelpful Norcroft strictness.

    ColourTransBlock32K() {
        m_anchor = nullptr;
        init();
    }
    ColourTransBlock32K(ColourTransBlock32K*& anchor)
    {
        m_anchor = &anchor;
        init();
    }
    ~ColourTransBlock32K() {
        if (m_anchor)
            m_anchor = nullptr;
        free();
    }

    // start of a sprite_put op. Really should never be zero.
    void init() { m_ptr.m_entries = nullptr; }

    // 32K case.
    void init32K(uint8_t* table) {
        m_magic1 = ThirtyTwo;
        m_ptr.m_entries = (uint8_t*)table;
        m_magic2 = ThirtyTwo;
    }

    // 32K+ case.
    void init32KPlus(void* table, uint32_t nColour,
                     uint32_t modeFlags, uint32_t log2bpp)
    {
        m_magic1 = ThirtyTwoPlus;
        m_ptr.m_header = new (table) Header32kPlus(nColour, modeFlags,
                                                   log2bpp);
        m_magic2 = ThirtyTwoPlus;
    }

    Error* makeColourTable(OS::Mode mode);

    uint8_t* entries() const {
        if (m_magic1 == ThirtyTwoPlus) // "32K+"
            return m_ptr.m_header->tableData();

        return m_ptr.m_entries;
    }

    Error* free() {
        uint8_t* ptr = m_ptr.m_entries;
        m_ptr.m_entries = nullptr; 

        if (ptr)
            return rma_free(ptr);
        return nullptr;
    }

    static uint32_t sizeOf32KPlusHeader() { return sizeof(Header32kPlus); }

    // A ColourTrans 32K Plus header, potentially pointed to by m_header.
    struct Header32kPlus {
        Header32kPlus(uint32_t nColour, uint32_t modeFlags, uint32_t log2bpp)
            : srcNColour(nColour), srcModeFlags(modeFlags), srcLog2BPP(log2bpp)
            , destCount(256), tableFormat(0), headerSize(sizeof(*this))
        { }

        uint32_t srcNColour;
        uint32_t srcModeFlags;
        uint32_t srcLog2BPP;
        uint32_t destCount;     // Number of entries in destination palette
        uint16_t tableFormat;   // Zero for this format
        uint16_t headerSize;    // sizeof(Header32kPlus) == CTrans32Kplus_ExpectedSize

        uint8_t* tableData() const { return (uint8_t*)this + sizeof(*this); }
    };

private:
    enum { ThirtyTwo = 0x2E4B3233, ThirtyTwoPlus = 0x2B4B3233 };

    // Do not change these three words!
    uint32_t m_magic1;
    union {
        uint8_t*       m_entries; // 32K table.
        Header32kPlus* m_header;  // 32K Plus table.
    } m_ptr;
    uint32_t m_magic2;

    ColourTransBlock32K** m_anchor;
};

// FIXME: Rename to show they're semi-Core? spriteutils?
// maybe some would be shared by DP, so V might not be a good fit.

_kernel_oserror* sprite_checkR5bit4(const Sprite::Selector& sprite,
                                    uint32_t gcol_action,
                                    const Sprite::Palette& palettePtr);

#if Medusa
uint32_t sprite_map565(uint32_t value, int rgb);
uint32_t sprite_map444(uint32_t value, int rgb);
uint32_t sprite_map555(uint32_t value, int rgb);

_kernel_oserror *sprite_make32Ktable(OS::Mode mode,
                                     const ColourTransBlock*& anchorBlock,
                                     PDriverVWorkspace *ws);
#endif
