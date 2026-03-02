#include "Sprite.h"

#include "RLib/OS.h"
#include "RLib/OSSpriteOp.h"
#include "RLib/Sprite.h"

_kernel_oserror* sprite_checkR5bit4(const Sprite::Selector& sprite,
                                    uint32_t gcol_action,
                                    const Sprite::Palette*& palettePtr)
{
    palettePtr = nullptr;

    if ((gcol_action & (1u << 4)) == 0)
        return nullptr;

    _kernel_oserror* err;
    int paletteSize;
    Sprite::Palette* ptr;
    OS::Mode mode;
    if ((err = OSSpriteOp::xreadPaletteSize(sprite,
                                             paletteSize, ptr, mode)) != nullptr)
        return err;
    
    int log2bpp;
    uint32_t psr;
    if ((err = OS::xreadModeVariable(mode, OS::ModeVar_Log2BPP, log2bpp, psr)) != nullptr)
        return err;

    if (paletteSize == 0 || log2bpp == 4 || log2bpp == 5)
        return nullptr;

    uint32_t bits_per_pixel = 1u << log2bpp;
    uint32_t colours = 1u << bits_per_pixel;
    if (paletteSize == colours)
        return nullptr;

    palettePtr = ptr;
    return nullptr;
}
