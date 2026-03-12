#pragma once

#include "OS.h"
#include "Types/ColourTrans.h"

namespace ColourTrans {

#include "ColourTransExtra.h"

static Error* xgenerateTableGetSize(const _kernel_swi_regs& regs, uint32_t& size);
static Error* xgenerateTable(const _kernel_swi_regs& regs);
static Error* xreturnGCOLForMode(uint32_t paletteEntry,
                                 uint32_t mode,
                                 uint32_t* palette,
                                 uint32_t& gcol);
static Error* xinvalidateCache(void);


} // namespace ColourTrans
