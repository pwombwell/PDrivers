#ifndef CORE_COLTRANS_H
#define CORE_COLTRANS_H

#include "Core/PDriver.h"
#include "Core/Workspace.h"

#include "kernel.h"
#include <new.h>

/* Constants from Hdr:ColourTrans. */
#define CTransMiscOp_SetWeights 0u
#define CTransMiscOp_ReturnPattern 1u
#define CTransMiscOp_CalibrationType 2u
#define CTransMiscOp_MAX 3u

#define CTrans32Kplus_SrcNColour 0u
#define CTrans32Kplus_SrcModeFlags 4u
#define CTrans32Kplus_SrcLog2BPP 8u
#define CTrans32Kplus_DestCount 12u
#define CTrans32Kplus_TableFormat 16u
#define CTrans32Kplus_HeaderSize 18u
#define CTrans32Kplus_TableData 20u
#define CTrans32Kplus_ExpectedSize 20u

/* ColourV interception handler.
 * pass_on is set non-zero if the call should be passed to the previous owner.
 */
_kernel_oserror *interceptcolour(CoreGlobalWorkspace *core_ws,
                                _kernel_swi_regs& regs,
                                int *pass_on);

/* Deal with calling the PaletteV and then read palette. */
uint32_t intcolour_readpalette(uint32_t pixval, uint32_t entries);

// Allows typesafe pointers to an opaque ColourTrans block.
// Subclassed by ColourTransBlock32K using inside knowledge of ColourTrans's
// workspace for 32K colour tables.
struct ColourTransBlock
{
};

// Fake a 3-word ColourTrans 32K block. This is for internal use only
// (obviously printer drivers count as internal use).
//
// From the ColourTrans source code:
//     12 byte output buffer for {"32K.", table pointer, "32K."}
//                            or {"32K+", table pointer, "32K+"}
struct ColourTransBlock32K : ColourTransBlock {
    struct Header32kPlus; // unhelpful Norcroft strictness.

    ColourTransBlock32K() { m_ptr.m_entries = nullptr; }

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
        uint16_t headerSize;    // CTrans32Kplus_ExpectedSize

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
};

#endif
