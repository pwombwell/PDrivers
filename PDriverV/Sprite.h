#pragma once

_kernel_oserror* sprite_checkR5bit4(OSSpriteOp::Flags areaValue,
                                    const Sprite::Area* area,
                                    Sprite::Id id,
                                    uint32_t gcol_action,
                                    const Sprite::Palette*& palettePtr);

#if Medusa
_kernel_oserror *sprite_make32Ktable(OS::Mode mode,
                                     const ColourTransBlock*& anchorBlock,
                                     PDriverVWorkspace *ws);

extern void sprite_clear32Ktable(PDriverVWorkspace *ws);
extern _kernel_oserror *sprite_free32Ktable(PDriverVWorkspace *ws);
#endif
