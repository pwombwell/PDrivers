#pragma once

#include "PDriverV.h"

#include "Core/ColTrans.h"

#include "RLib/Sprite.h"

struct SpriteState {
    Size clip;              // Origin part stored in workspace - could move here?
    Sprite::Info info;

    const Sprite::Palette* palette; // Used in preference to colourtrans table.
    const ColourTransBlock* table; // Only used if palette == nullptr.
};

// FIXME: Rename to show they're semi-Core? spriteutils?
// maybe some would be shared by DP, so V might not be a good fit.

_kernel_oserror* sprite_checkR5bit4(const Sprite::Selector& sprite,
                                    uint32_t gcol_action,
                                    const Sprite::Palette*& palettePtr);

#if Medusa
uint32_t sprite_map565(uint32_t value, int rgb);
uint32_t sprite_map444(uint32_t value, int rgb);
uint32_t sprite_map555(uint32_t value, int rgb);

_kernel_oserror *sprite_make32Ktable(OS::Mode mode,
                                     const ColourTransBlock*& anchorBlock,
                                     PDriverVWorkspace *ws);
#endif
