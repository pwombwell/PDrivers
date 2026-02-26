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

#endif
