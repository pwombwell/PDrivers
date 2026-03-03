#ifndef CORE_WRCH_H
#define CORE_WRCH_H

#include <stdint.h>

#include "kernel.h"

class CoreGlobalWorkspace;

/* The WrchV interception routine. */
_kernel_oserror *interceptwrch(CoreGlobalWorkspace *core_ws, uint8_t ch);

/* Deal with a VDU 26 sequence (set default box and cursors). */
_kernel_oserror *wrch_defaultbox(CoreGlobalWorkspace *core_ws);

/* Deal with OS_SpriteOp reason code &18 (select sprite for VDU code). */
_kernel_oserror *wrch_selectsprite(CoreGlobalWorkspace *core_ws,
                                  const void *sprite_area,
                                  const void *sprite_name);

#endif
