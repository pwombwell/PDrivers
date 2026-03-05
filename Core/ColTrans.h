#ifndef CORE_COLTRANS_H
#define CORE_COLTRANS_H

#include <new.h>

class CoreWS;

/* ColourV interception handler.
 * pass_on is set non-zero if the call should be passed to the previous owner.
 */
_kernel_oserror *interceptcolour(CoreWS *core_ws,
                                int* regs,
                                int *pass_on);

/* Deal with calling the PaletteV and then read palette. */
uint32_t intcolour_readpalette(uint32_t pixval, uint32_t entries);

// Allows typesafe pointers to an opaque ColourTrans block.
// Subclassed by ColourTransBlock32K using inside knowledge of ColourTrans's
// workspace for 32K colour tables.
struct ColourTransBlock
{
};

#endif
