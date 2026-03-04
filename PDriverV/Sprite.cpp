#include "Core/PDriver.h"
#include "Sprite.h"

#include "Core/ColourUtils.h"
#include "GlobalWS.h"

#include "RLib/OS.h"
#include "RLib/OSSpriteOp.h"
#include "RLib/Sprite.h"

_kernel_oserror* sprite_checkR5bit4(const Sprite::Selector& sprite,
                                    uint32_t gcol_action,
                                    Sprite::Palette& palette)
{
    if ((gcol_action & (1u << 4)) == 0)
        return nullptr;

    _kernel_oserror* err;
    OS::Mode mode;
    if ((err = OSSpriteOp::xreadPalette(sprite, palette, mode)) != nullptr)
        return err;

    int log2bpp;
    uint32_t psr;
    if ((err = OS::xreadModeVariable(mode, OS::ModeVar_Log2BPP, log2bpp, psr)) != nullptr)
        return err;

     // If the sprite has no palette, or if it's 16 or 32bpp, then this is all
     // irrelevant - we use a different strategy so return.
    if (palette.size() == 0 || log2bpp == 4 || log2bpp == 5)
        return nullptr;

    uint32_t bpp = 1u << log2bpp; // bpp in sprite's mode
    uint32_t colours = 1u << bpp; // max num of colours in sprite's mode

    // FIXME: 256 colour sprites with 64-entry palettes are not supported.
    // (as in the ARM original)
    if (palette.size() != colours)
        palette.invalidate();

    return nullptr;
}

#if Medusa
uint32_t sprite_map444(uint32_t value, int rgb) {
    uint32_t r = (value >> 0) & 0xFu;
    uint32_t g = (value >> 4) & 0xFu;
    uint32_t b = (value >> 8) & 0xFu;
    if (rgb) {
        uint32_t tmp = r;
        r = b;
        b = tmp;
    }
    r = (r << 4) | r;
    g = (g << 4) | g;
    b = (b << 4) | b;
    return (b << 16) | (g << 8) | r;
}

uint32_t sprite_map555(uint32_t value, int rgb) {
    uint32_t r = (value >> 0) & 0x1Fu;
    uint32_t g = (value >> 5) & 0x1Fu;
    uint32_t b = (value >> 10) & 0x1Fu;
    if (rgb) {
        uint32_t tmp = r;
        r = b;
        b = tmp;
    }
    r = (r << 3) | (r >> 2);
    g = (g << 3) | (g >> 2);
    b = (b << 3) | (b >> 2);
    return (b << 16) | (g << 8) | r;
}

uint32_t sprite_map565(uint32_t value, int rgb) {
    uint32_t r = (value >> 0) & 0x1Fu;
    uint32_t g = (value >> 5) & 0x3Fu;
    uint32_t b = (value >> 11) & 0x1Fu;
    if (rgb) {
        uint32_t tmp = r;
        r = b;
        b = tmp;
    }
    r = (r << 3) | (r >> 2);
    g = (g << 2) | (g >> 4);
    b = (b << 3) | (b >> 2);
    return (b << 16) | (g << 8) | r;
}

_kernel_oserror *sprite_make32Ktable(OS::Mode mode,
                                     const ColourTransBlock *&anchorBlock,
                                     PDriverVWorkspace *ps_ws)
{
    Sprite::ModeWord modeWord(mode);
    Sprite::Type spriteType = modeWord.type();

    uint32_t headerSize = 0;
    if (spriteType != Sprite::Type_Bpp16 &&
        spriteType != Sprite::Type_Bpp32)
    {
        headerSize = ColourTransBlock32K::sizeOf32KPlusHeader();
    }

    _kernel_oserror *err;
    uint32_t psr;
    int32_t nColour;
    if ((err = OS::xreadModeVariable(mode,
                                     OS::ModeVar_NColour,
                                     nColour, psr)) != nullptr)
        return err;

    int32_t modeFlags;
    if ((err = OS::xreadModeVariable(mode,
                                     OS::ModeVar_ModeFlags,
                                     modeFlags, psr)) != nullptr)
        return err;

    int32_t log2bpp;
    if ((err = OS::xreadModeVariable(mode,
                                     OS::ModeVar_Log2BPP,
                                     log2bpp, psr)) != nullptr)
        return err;

    nColour++; // NColour is 1 less. Note 32bpp modes return -1 (Why?!)
    if (nColour == 0u) {
        // 32bpp, so 16M colours.
        nColour = 32*1024;  // 16M can use a more reasonable 32k
        headerSize = 0;    //     and headerless '32K.'
        modeFlags &= ~ModeFlag_DataFormatSub_RGB; //and always BGR
    }

    if (nColour == 64*1024 && (modeFlags & ModeFlag_64k) != 0u)
        nColour = 32*1024;  // Discriminate 5:6:5 and 5:5:5

    uint32_t (*map_fn)(uint32_t, int);
    if (nColour < 32*1024)
        map_fn = sprite_map444;
    else if (nColour == 32u * 1024u)
        map_fn = sprite_map555;
    else
        map_fn = sprite_map565;

    bool rgbFlag = (modeFlags & ModeFlag_DataFormatSub_RGB) != 0;

    // Allocate a block that includes any header, followed by entries.
    uint32_t entries = nColour;
    uint32_t totalBytes = entries + headerSize;
    void* table;
    if ((err = rma_claim(totalBytes, table)) != nullptr)
        return err;

    if (headerSize == 0)
        ps_ws->colourTrans32K.init32K(table);
    else
        ps_ws->colourTrans32K.init32KPlus(table, nColour - 1,
                                          modeFlags, log2bpp);

    anchorBlock = &ps_ws->colourTrans32K;

    uint8_t* tableEntry = ps_ws->colourTrans32K.entries();
    for (int32_t col = nColour - 1; col >= 0; --col) {
        uint32_t bgr = map_fn((uint32_t)col, rgbFlag);
        uint8_t grey = ColourUtils_rgbtogrey(bgr << 8);
        tableEntry[col] = grey;
    }

    return nullptr;
}
#endif
