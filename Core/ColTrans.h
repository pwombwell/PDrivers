#ifndef CORE_COLTRANS_H
#define CORE_COLTRANS_H

#include <stdint.h>

#include "kernel.h"
#include "Core/Workspace.h"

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

// Fake a ColourTrans 32K Plus header.
struct Header32kPlus {
    uint32_t srcNColour;
    uint32_t srcModeFlags;
    uint32_t srcLog2BPP;
    uint32_t destCount;     // Number of entries in destination palette
    uint16_t tableFormat;   // Zero for this format
    uint16_t headerSize;    // CTrans32Kplus_ExpectedSize

    uint8_t* tableData() const { return (uint8_t*)this + sizeof(*this); }
};

// Fake a 3-word ColourTrans 32K block. This is for internal use only
// (obviously printer drivers count as internal use).
//
// From the ColourTrans source code:
//     12 byte output buffer for {"32K.", table pointer, "32K."}
//                            or {"32K+", table pointer, "32K+"}
struct ColourTrans32k {
    ColourTrans32k() : header(nullptr) { }

    void init32k() {
        magic1 = magic2 = 0x2E4B3233; // "32K."
    }
    void init32kPlus() {
        magic1 = magic2 = 0x2B4B3233; // "32K+"
    }

    uint8_t* entries() const {
        if (header)
            return header->tableData();
        
        return nullptr;
    }

private:
    // Do not change these three words!
    uint32_t magic1;
    Header32kPlus* header;
    uint32_t magic2;
} 

#endif
