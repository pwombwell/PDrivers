#include "Core/PDriver.h"
#include "Sprite.h"

#include "Colour.h"
#include "GlobalWS.h"
#include "JobWS.h"
#include "PDriverPS.h"
#include "Private.h"

#include "Common/ColTrans.h"
#include "Common/Sprite.h"

#include "Core/Colour.h"
#include "Core/ColourUtils.h"
#include "Core/ColTrans.h"
#include "Core/Constants.h"
#include "Core/Intercept.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <stddef.h>

#if Medusa
extern const uint32_t SpriteType_New16bpp;
extern const uint32_t SpriteType_New32bpp;
#endif

/* External helpers. */
_kernel_oserror *pdriver_escape_error(void);

#if Medusa
static const uint32_t sprite_fake_mask_colour = 0x00FFFFFFu;
#endif

#if PSDebugEscapes
static _kernel_oserror *readescapestate(int *escaped) {
    _kernel_oserror *err = XOS_ReadEscapeState(escaped);
    if (!err) {
        volatile uint32_t *debug_ptr = (volatile uint32_t *)(uintptr_t)0x100000;
        *debug_ptr = (*escaped) ? 1u : 0u;
    }
    return err;
}
#endif

static _kernel_oserror *sprite_check_escape(void) {
    int escaped = 0;
#if PSDebugEscapes
    _kernel_oserror *err = readescapestate(&escaped);
#else
    _kernel_oserror *err = XOS_ReadEscapeState(&escaped);
#endif
    if (err) {
        return err;
    }
    if (escaped) {
        return pdriver_escape_error();
    }
    return nullptr;
}

static uint32_t sprite_ror(uint32_t value, uint32_t shift) {
    shift &= 31u;
    if (shift == 0u)
        return value;

    return (value >> shift) | (value << (32u - shift));
}


static _kernel_oserror *sprite_translateby(int32_t dx,
                                           int32_t dy,
                                           PDriverWS& psWS)
{
    if ((dx | dy) == 0)
        return nullptr;

    _kernel_oserror *err = output_coordpair(dx, dy, psWS);
    if (err) {
        return err;
    }
    return output_immstring("T\n", psWS);
}

#if Medusa
_kernel_oserror *sprite_output32bpp(const Sprite::Selector& spriteSel,
                                    const Sprite::Info& spriteInfo,
                                    int32_t widthPixels,
                                    int32_t heightPixels,
                                    bool useMask,
                                    JobWS& jobWS,
                                    PDriverWS& psWS)
{
    const uint32_t clippedWidth = (uint32_t)widthPixels;
    const uint32_t clippedHeight = (uint32_t)heightPixels;
    _kernel_oserror *err;
    Sprite::ResolvedSelector sprite;
    if ((err = spriteSel.resolve(sprite)) != nullptr)
        return err;

    // ASCII85 encoding only used with PS Level 2, but the constructor
    // doesn't do anything much, so fine to always construct.
    Ascii85 ascii85(jobWS);

    if (jobWS.document().level2()) {
        // Flush BPUT so ASCII85 can reuse its buffers.
        if ((err = ascii85.begin()) != nullptr)
            return err;
    }

    const Sprite::HeaderView hdr = sprite.header();
    const uint8_t* image = hdr.imagePtr();
    const uint8_t* mask = nullptr;
    if (useMask)
        mask = hdr.maskPtr();

    uint32_t image_row_bytes = hdr.rowBytes();
   
    uint32_t modeFlags;
    if ((err = OS::xreadModeVariable(hdr.mode(),
                                     OS::ModeVar_ModeFlags,
                                     modeFlags)) != nullptr)
        return err;

    modeFlags &= ModeFlag_DataFormatFamily_Mask | ModeFlag_DataFormatSub_RGB;

    uint32_t mask_row_bytes = 0;
    if (mask)
        mask_row_bytes = ((spriteInfo.width() + 31u) >> 5) * 4u;

    uint32_t row_index = hdr.height() - 1u - (uint32_t)jobWS.document().sourceClipY();
    image += row_index * image_row_bytes;
    if (mask) {
        mask += row_index * mask_row_bytes;
    }

    err = output_coordpair(widthPixels, heightPixels, psWS);
    if (err) {
        return err;
    }
    err = output_immstring("S32\n", psWS);
    if (err) {
        return err;
    }

    for (uint32_t row = 0; row < clippedHeight; ++row) {
        err = sprite_check_escape();
        if (err) {
            return err;
        }

        uint32_t pixel_index = (uint32_t)jobWS.document().sourceClipX();
        const uint8_t *img_ptr = image + (pixel_index << 2);
        const uint8_t *mask_ptr = mask;
        uint32_t mask_word = 0;
        if (mask) {
            uint32_t word_index = pixel_index >> 5;
            mask_ptr = mask + (word_index << 2);
            mask_word = *(const uint32_t *)mask_ptr;
            mask_ptr += 4;
            mask_word >>= (pixel_index & 31u);
        }

        for (uint32_t col = 0; col < clippedWidth; ++col) {
            uint32_t pixel;
            int do_swizzle = 0;
            if (mask) {
                if ((mask_word & 1u) == 0u) {
                    img_ptr += 4;
                    pixel = sprite_fake_mask_colour;
                } else {
                    pixel = *(const uint32_t *)img_ptr;
                    img_ptr += 4;
                    do_swizzle = 1;
                }
                mask_word >>= 1;
            } else {
                pixel = *(const uint32_t *)img_ptr;
                img_ptr += 4;
                do_swizzle = 1;
            }

            if (do_swizzle && (modeFlags & ModeFlag_DataFormatSub_RGB) != 0u) {
                uint32_t lr = pixel << 8;
                pixel &= 0x0000FF00u;
                pixel |= sprite_ror(lr, 24u);
            }

            if (jobWS.document().level2()) {
                if ((err = ascii85.output(uint8_t(pixel & 0xFFu))) != nullptr)
                    return err;
                if ((err = ascii85.output(uint8_t((pixel >> 8) & 0xFFu))) != nullptr)
                    return err;
                if ((err = ascii85.output(uint8_t((pixel >> 16) & 0xFFu))) != nullptr)
                    return err;
            } else {
                if ((err = output_hexbyte((uint8_t)(pixel & 0xFFu), psWS)) != nullptr)
                    return err;
                if ((err = output_hexbyte((uint8_t)((pixel >> 8) & 0xFFu), psWS)) != nullptr)
                    return err;
                if ((err = output_hexbyte((uint8_t)((pixel >> 16) & 0xFFu), psWS)) != nullptr)
                    return err;
            }

            pixel_index++;
            if (mask && (pixel_index & 31u) == 0u) {
                mask_word = *(const uint32_t *)mask_ptr;
                mask_ptr += 4;
            }

            if (!jobWS.document().level2() && (pixel_index & 31u) == 0u) {
                err = output_character('\n', psWS);
                if (err) {
                    return err;
                }
            }
        }

        image -= image_row_bytes;
        if (mask) {
            mask -= mask_row_bytes;
        }
    }

    if (jobWS.document().level2()) {
        return ascii85.end();
    }
    return output_character('\n', psWS);
}

_kernel_oserror *sprite_output16bpp(const Sprite::Selector& spriteSel,
                                    const Sprite::Info& spriteInfo,
                                    int32_t widthPixels,
                                    int32_t heightPixels,
                                    bool useMask,
                                    JobWS& jobWS,
                                    PDriverWS& psWS)
{
    const uint32_t clippedWidth = (uint32_t)widthPixels;
    const uint32_t clippedHeight = (uint32_t)heightPixels;
    Error* err;
    Sprite::ResolvedSelector sprite;
    if ((err = spriteSel.resolve(sprite)) != nullptr)
        return err;

    // ASCII85 encoding only used with PS Level 2, but the constructor
    // doesn't do anything much, so fine to always construct.
    Ascii85 ascii85(jobWS);

    if (jobWS.document().level2()) {
        // Flush BPUT so ASCII85 can reuse its buffers.
        if ((err = ascii85.begin()) != nullptr)
            return err;
    }

    const Sprite::HeaderView hdr = sprite.header();
    const uint8_t* image = hdr.imagePtr();
    const uint8_t* mask = nullptr;
    if (useMask)
        mask = hdr.maskPtr();

    uint32_t image_row_bytes = hdr.rowBytes();

    uint32_t modeFlags;
    if ((err = OS::xreadModeVariable(hdr.mode(),
                                     OS::ModeVar_ModeFlags,
                                     modeFlags)) != nullptr)
        return err;

    uint32_t ncolour;
    if ((err = OS::xreadModeVariable(hdr.mode(),
                                     OS::ModeVar_NColour,
                                     ncolour)) != nullptr)
        return err;

    ncolour++;
    if (ncolour == 65536u && (modeFlags & ModeFlag_FullPalette) != 0u) {
        ncolour >>= 1;
    }

    uint32_t (*map_fn)(uint32_t, int) = sprite_map565;
    if (ncolour < 32768u) {
        map_fn = sprite_map444;
    } else if (ncolour == 32768u) {
        map_fn = sprite_map555;
    }
    int rgb = (modeFlags & ModeFlag_DataFormatSub_RGB) != 0u;

    uint32_t mask_row_bytes = 0;
    if (mask)
        mask_row_bytes = ((spriteInfo.width() + 31u) >> 5) * 4u;

    uint32_t row_index = hdr.height() - 1u - (uint32_t)jobWS.document().sourceClipY();
    image += row_index * image_row_bytes;
    if (mask) {
        mask += row_index * mask_row_bytes;
    }

    err = output_coordpair(widthPixels, heightPixels, psWS);
    if (err) {
        return err;
    }
    err = output_immstring("S32\n", psWS);
    if (err) {
        return err;
    }

    for (uint32_t row = 0; row < clippedHeight; ++row) {
        err = sprite_check_escape();
        if (err) {
            return err;
        }

        uint32_t pixel_index = (uint32_t)jobWS.document().sourceClipX();
        const uint8_t *img_ptr = image + (pixel_index << 1);
        img_ptr = (const uint8_t *)((uintptr_t)img_ptr & ~3u);
        uint32_t pixel_word = *(const uint32_t *)img_ptr;
        img_ptr += 4;
        if ((pixel_index & 1u) != 0u) {
            pixel_word >>= 16;
        }

        const uint8_t *mask_ptr = mask;
        uint32_t mask_word = 0;
        if (mask) {
            uint32_t word_index = pixel_index >> 5;
            mask_ptr = mask + (word_index << 2);
            mask_word = *(const uint32_t *)mask_ptr;
            mask_ptr += 4;
            mask_word >>= (pixel_index & 31u);
        }

        for (uint32_t col = 0; col < clippedWidth; ++col) {
            uint32_t packed_pixel;
            if (mask) {
                if ((mask_word & 1u) != 0u) {
                    packed_pixel = pixel_word & 0xFFFFu;
                } else {
                    packed_pixel = sprite_fake_mask_colour & 0xFFFFu;
                }
                mask_word >>= 1;
            } else {
                packed_pixel = pixel_word & 0xFFFFu;
            }

            uint32_t pixel = map_fn(packed_pixel, rgb);

            if (jobWS.document().level2()) {
                if ((err = ascii85.output(uint8_t(pixel & 0xFFu))) != nullptr)
                    return err;
                if ((err = ascii85.output(uint8_t((pixel >> 8) & 0xFFu))) != nullptr)
                    return err;
                if ((err = ascii85.output(uint8_t((pixel >> 16) & 0xFFu))) != nullptr)
                    return err;
            } else {
                if ((err = output_hexbyte((uint8_t)(pixel & 0xFFu), psWS)) != nullptr)
                    return err;
                if ((err = output_hexbyte((uint8_t)((pixel >> 8) & 0xFFu), psWS)) != nullptr)
                    return err;
                if ((err = output_hexbyte((uint8_t)((pixel >> 16) & 0xFFu), psWS)) != nullptr)
                    return err;
            }

            if ((pixel_index & 1u) == 0u) {
                pixel_word >>= 16;
            } else {
                pixel_word = *(const uint32_t *)img_ptr;
                img_ptr += 4;
            }
            pixel_index++;

            if (mask && (pixel_index & 31u) == 0u) {
                mask_word = *(const uint32_t *)mask_ptr;
                mask_ptr += 4;
            }

            if (!jobWS.document().level2() && (pixel_index & 31u) == 0u) {
                err = output_character('\n', psWS);
                if (err) {
                    return err;
                }
            }
        }

        image -= image_row_bytes;
        if (mask) {
            mask -= mask_row_bytes;
        }
    }

    if (jobWS.document().level2()) {
        return ascii85.end();
    }
    return output_character('\n', psWS);
}
#endif

static _kernel_oserror *sprite_setcolour(uint32_t *colourbounds_base,
                                        uint32_t *colourbounds_entry,
                                        const ColourTrans::Block* table,
                                        const Sprite::Palette& palette,
                                        CoreWS& ws)
{
    // FIXME: Share with (at least PDF)
    (void)colourbounds_base;
    JobWS& jobWS((JobWS&)ws.currentws);
    PDriverWS& psWS = (PDriverWS&)ws;

    uint32_t pixval = (uint32_t)((uintptr_t)colourbounds_entry -
                                 (uintptr_t)colourbounds_base);

    uint32_t rgb;
    if (palette.size() > 0) {
        rgb = palette[pixval].on;
#if Medusa
    // Is it our truecolour translation table?
    } else if (table == psWS.m_colourTransAnchor) {
        // If so, the translation has already been done when we
        // plotted the chunk into the temporary sprite, so just
        // expand this grey level to RGB
        uint32_t grey = pixval & 0xFFu;
        rgb = grey | (grey << 8) | (grey << 16);
#endif
    } else if (table != nullptr) {
        uint8_t value = ((const uint8_t *)table)[pixval >> 2];
        if ((jobWS.info.features & PDriverInfo::Colour_Colour) != 0) {
            rgb = jobWS.getPixelValuesTable()[value];
        } else {
            rgb = value | (value << 8) | (value << 16);
        }
    } else {
        rgb = pixval_lookup(pixval >> 2, jobWS);
    }

    _kernel_oserror *err = colour_setrealrgb(rgb, ws);
    if (err)
        return err;

#if PSCoordSpeedUps
    return colour_ensure(ws);
#else
    return nullptr;
#endif
}

static _kernel_oserror *sprite_scaling(OS::Mode spriteMode,
                                      const int32_t *scale_factors,
                                      CoreJobWS *core_job_ws,
                                      PDriverWS& psWS,
                                      uint32_t *log2bpc_out)
{
    int32_t scale_x = 1;
    int32_t scale_y = 1;
    int32_t scale_x_div = 1;
    int32_t scale_y_div = 1;
    _kernel_oserror* err;

    if (scale_factors != nullptr && scale_factors != (const int32_t *)-1) {
        scale_x = scale_factors[0];
        scale_y = scale_factors[1];
        scale_x_div = scale_factors[2];
        scale_y_div = scale_factors[3];
    }

    uint32_t log2bpc;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPC, log2bpc)) != nullptr)
        return err;

    scale_x_div <<= (int32_t)log2bpc;
    if (log2bpc_out) {
        *log2bpc_out = log2bpc;
    }

    scale_x <<= core_job_ws->screenVars.currxeig;
    scale_y <<= core_job_ws->screenVars.curryeig;

    err = output_coordpair(scale_x, scale_x_div, psWS);
    if (err) {
        return err;
    }
    err = output_coordpair(scale_y, scale_y_div, psWS);
    if (err) {
        return err;
    }
    err = output_immstring("SS\n", psWS);
    if (err) {
        return err;
    }

    uint32_t log2bpp;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPP, log2bpp)) != nullptr)
        return err;

    uint32_t bits_per_pixel = 1u << log2bpp;
    err = output_numberspace((int32_t)bits_per_pixel, psWS);
    if (err) {
        return err;
    }
    return output_immstring("SM\n", psWS);
}

static _kernel_oserror *sprite_createtempsprite(OS::Mode spriteMode,
                                               uint32_t log2bpc,
                                               PDriverWS& psWS)
{
    uint32_t widthPixels = 256 >> log2bpc;
    _kernel_oserror* err;

    if ((err = XOS_SpriteInitArea(&psWS.sprarea.area)) != nullptr)
        return err;

    Sprite::Selector tmp(&psWS.sprarea.area, "tmp");
    Sprite::ResolvedSelector tmpAddress;

    if ((err = Sprite::xcreateSprite(tmp, false, widthPixels, 64,
                                     spriteMode)) != nullptr)
        return err;

#if Medusa
    // Create a second identical sprite to hold the mask data
    Sprite::Selector msk(&psWS.sprarea.area, "msk");
    Sprite::ResolvedSelector mskAddress;

    if ((err = Sprite::xcreateSprite(msk, false, widthPixels, 64,
                                     spriteMode)) != nullptr)
        return err;

    if ((err = msk.resolve(mskAddress)) != nullptr)
        return err;

    psWS.spritemskaddress = mskAddress.id().header();
#else
    // Give the sprite a mask
    if ((err == OSSpriteOp::xcreateMask(tmp) != nullptr)
        return err;
#endif

    if ((err = tmp.resolve(tmpAddress)) != nullptr)
        return err;

    psWS.globaltempws.spritePlotting.spriteaddress = tmpAddress.id().header();

    return nullptr;
}

#if PSSprRLEncode
static _kernel_oserror *sprite_outputstring(PDriverWS& psWS)
{
    uint32_t length = psWS.globaltempws.spritePlotting.sprstringlen;
    if (length == 0)
        return nullptr;

    _kernel_oserror *err = output_numberspace((int32_t)length, psWS);
    if (err) {
        return err;
    }

    const char *str = psWS.globaltempws.spritePlotting.sprstring;
#if PSSprRLMaxStr > 32
    uint32_t line_count = 33;
#endif

    for (uint32_t i = 0; i < length; ++i) {
#if PSSprRLMaxStr > 32
        if (--line_count == 0u) {
            if ((err = output_character('\n', psWS)) != nullptr)
                return err;
            if ((err = sprite_check_escape()) != nullptr)
                return err;

            line_count = 32;
        }
#endif
        if ((err = output_hexbyte(str[i], psWS)) != nullptr)
            return err;
    }

    if ((err = output_character('\n', psWS)) != nullptr)
        return err;
    if ((err = sprite_check_escape()) != nullptr)
        return err;

    psWS.globaltempws.spritePlotting.sprstringlen = 0;
    return nullptr;
}

static _kernel_oserror *sprite_outputrun(uint8_t value,
                                        uint32_t count,
                                    PDriverWS& psWS)
{
    int32_t neg = -(int32_t)count;
    _kernel_oserror *err = output_numberspace(neg, psWS);
    if (err) {
        return err;
    }
    err = output_number((int32_t)value, psWS);
    if (err) {
        return err;
    }
    err = output_character('\n', psWS);
    if (err) {
        return err;
    }
    return sprite_check_escape();
}

static _kernel_oserror *sprite_outputstring_L2(Ascii85& ascii85,
                                               PDriverWS& psWS)
{
    uint32_t length = psWS.globaltempws.spritePlotting.sprstringlen;
    if (length == 0)
        return nullptr;

    _kernel_oserror *err = ascii85.output((uint8_t)(length - 1u));
    if (err)
        return err;

    if ((err = ascii85.output((const uint8_t*)psWS.globaltempws.spritePlotting.sprstring,
                              length)) != nullptr)
        return err;

    psWS.globaltempws.spritePlotting.sprstringlen = 0;
    return nullptr;
}

static _kernel_oserror *sprite_outputrun_L2(uint8_t value,
                                           uint32_t count,
                                           Ascii85& ascii85,
                                           PDriverWS& psWS)
{
    while (count > 0u) {
        uint32_t run = count > 128u ? 128u : count;
        uint8_t len_byte = (uint8_t)(257u - run);
        _kernel_oserror *err = ascii85.output(len_byte);
        if (err) {
            return err;
        }
        err = ascii85.output(value);
        if (err) {
            return err;
        }
        count -= run;
    }
    return sprite_check_escape();
}

static _kernel_oserror *sprite_outputbyte_L2(uint32_t value,
                                            Ascii85& ascii85,
                                            PDriverWS& psWS)
{
    char last = psWS.globaltempws.spritePlotting.sprlastbyte;
    uint8_t stringlen = psWS.globaltempws.spritePlotting.sprstringlen;
    uint32_t repeatcount = psWS.globaltempws.spritePlotting.sprrepeatcount;

    if (value == last) {
        repeatcount += 1u;
    } else {
        uint32_t total = repeatcount + stringlen;
        if (total <= PSSprRLMaxStrL2 && repeatcount <= (PSSprRLMinRunL2 + 1u)) {
            goto sprite_outputbyte_L2_extend;
        }

        _kernel_oserror *err = sprite_outputstring_L2(ascii85, psWS);
        if (err) {
            return err;
        }
        stringlen = 0;

        if (repeatcount < PSSprRLMinRunL2) {
            goto sprite_outputbyte_L2_extend;
        }

        err = sprite_outputrun_L2(last, repeatcount, ascii85, psWS);
        if (err) {
            return err;
        }

        last = (uint8_t)value;
        repeatcount = 1u;
        goto sprite_outputbyte_L2_store;
    }

    goto sprite_outputbyte_L2_store;

sprite_outputbyte_L2_extend: {
        char *str = psWS.globaltempws.spritePlotting.sprstring;
        while (repeatcount > 0u) {
            str[stringlen++] = last;
            repeatcount -= 1u;
        }
        last = (uint8_t)value;
        repeatcount = 1u;
    }

sprite_outputbyte_L2_store:
    psWS.globaltempws.spritePlotting.sprlastbyte = last;
    psWS.globaltempws.spritePlotting.sprstringlen = stringlen;
    psWS.globaltempws.spritePlotting.sprrepeatcount = repeatcount;
    return nullptr;
}

static _kernel_oserror *sprite_outputbyte(uint32_t value,
                                         Ascii85& ascii85,
                                         JobWS& jobWS,
                                         PDriverWS& psWS)
{
    if (jobWS.document().level2()) {
        return sprite_outputbyte_L2(value, ascii85, psWS);
    }

    uint8_t last = psWS.globaltempws.spritePlotting.sprlastbyte;
    uint8_t stringlen = psWS.globaltempws.spritePlotting.sprstringlen;
    uint32_t repeatcount = psWS.globaltempws.spritePlotting.sprrepeatcount;

    if (value == last) {
        repeatcount += 1u;
        goto sprite_outputbyte_store;
    }

    {
        uint32_t total = repeatcount + stringlen;
        if (total <= PSSprRLMaxStr && repeatcount <= (PSSprRLMinRun + 1u)) {
            goto sprite_outputbyte_extend;
        }
    }

    {
        _kernel_oserror *err = sprite_outputstring(psWS);
        if (err) {
            return err;
        }
        stringlen = 0;
    }

    if (repeatcount < PSSprRLMinRun) {
        goto sprite_outputbyte_extend;
    }

    {
        _kernel_oserror *err = sprite_outputrun(last, repeatcount, psWS);
        if (err) {
            return err;
        }
    }

    last = (char)value;
    repeatcount = 1u;
    goto sprite_outputbyte_store;

sprite_outputbyte_extend: {
        char *str = psWS.globaltempws.spritePlotting.sprstring;
        while (repeatcount > 0u) {
            str[stringlen++] = last;
            repeatcount -= 1u;
        }
        last = (uint8_t)value;
        repeatcount = 1u;
    }

sprite_outputbyte_store:
    psWS.globaltempws.spritePlotting.sprlastbyte = last;
    psWS.globaltempws.spritePlotting.sprstringlen = stringlen;
    psWS.globaltempws.spritePlotting.sprrepeatcount = repeatcount;

    return nullptr;
}

static _kernel_oserror *sprite_putmaskbyte(uint32_t *outbits,
                                          Ascii85& ascii85,
                                          JobWS& jobWS,
                                          PDriverWS& psWS)
{
    uint8_t value = (uint8_t)((*outbits >> 24) & 0xFFu);
#if PSSprInverted
    value ^= 0xFFu;
#endif
    *outbits &= 0x00FFFFFFu;
    *outbits |= 0x01000000u;
    return sprite_outputbyte(value, ascii85, jobWS, psWS);
}

static _kernel_oserror *sprite_endoutput(Ascii85& ascii85,
                                        JobWS& jobWS,
                                        PDriverWS& psWS)
{
    _kernel_oserror *err;
    if (jobWS.document().level2()) {
        err = sprite_outputbyte(0x100u, ascii85, jobWS, psWS);
        if (err) {
            return err;
        }
        err = sprite_outputstring_L2(ascii85, psWS);
        if (err) {
            return err;
        }
        err = ascii85.output(128u);
        if (err) {
            return err;
        }
        return ascii85.end();
    }

    err = sprite_outputbyte(0x100u, ascii85, jobWS, psWS);
    if (err) {
        return err;
    }
    return sprite_outputstring(psWS);
}
#else
static _kernel_oserror *sprite_putmaskbyte(uint32_t *outbits,
                                          Ascii85& ascii85,
                                          JobWS& jobWS,
                                          PDriverWS& psWS)
{
    (void)ascii85;
    (void)jobWS;
    uint8_t value = (uint8_t)((*outbits >> 24) & 0xFFu);
#if PSSprInverted
    value ^= 0xFFu;
#endif
    *outbits &= 0x00FFFFFFu;
    *outbits |= 0x01000000u;
    return output_hexbyte(value, psWS);
}
#endif

static _kernel_oserror *sprite_putchunk_allatonce(const uint8_t *data_base,
                                                 int32_t width_bits,
                                                 uint32_t bits_per_pixel,
                                        const ColourTrans::Block* table,
                                        const Sprite::Palette& palette,
                                                 uint32_t pixel_mask,
                                                 int32_t height,
                                                CoreJobWS *core_job_ws,
                                                 JobWS& jobWS,
                                                 PDriverWS& psWS)
{
    uint32_t log2bpp = psWS.globaltempws.spritePlotting.spritelog2bpp;
    int32_t width_pixels = width_bits >> (int32_t)log2bpp;

    _kernel_oserror *err = output_coordpair(width_pixels, height, psWS);
    if (err) {
        return err;
    }
    err = output_immstring("SN\n", psWS);
    if (err) {
        return err;
    }

    Ascii85 ascii85(jobWS);

#if PSSprRLEncode
    if (jobWS.document().level2()) {
        // Flush bput before any ascii85.
        if ((err = ascii85.begin()) != nullptr)
            return err;
    }
    psWS.globaltempws.spritePlotting.sprstringlen = 0;
    psWS.globaltempws.spritePlotting.sprrepeatcount = 0;
#endif

    const uint8_t *row = data_base;
    for (int32_t row_idx = 0; row_idx < height; ++row_idx) {
        int32_t bit = 0;
        uint32_t word = 0;
#if !PSSprRLEncode
        int32_t line_count = 33;
#endif

        while (bit < width_bits) {
            if ((bit & 31) == 0) {
                word = ((const uint32_t *)row)[(uint32_t)bit >> 5];
            }

            uint32_t pixval = word & pixel_mask;
            uint32_t grey;

            if (palette.size() > 0) {
                grey = palette[pixval].on;
#if Medusa
            } else if (table == psWS.m_colourTransAnchor) {
                grey = pixval;
#endif
            } else if (table != nullptr) {
                // FIXME: PDF casts to uint8_t? Which is correct?
                uint32_t rgb = ((const uint32_t*)table)[pixval * 2u];
                grey = ColourUtils_rgbtogrey(rgb);
            } else {
                uint32_t rgb = pixval_lookup(pixval, *core_job_ws);
                grey = ColourUtils_rgbtogrey(rgb);
            }

#if PSSprRLEncode
            err = sprite_outputbyte(grey, ascii85, jobWS, psWS);
            if (err) {
                return err;
            }
#else
            if (--line_count == 0) {
                err = output_character('\n', psWS);
                if (err) {
                    return err;
                }
                err = sprite_check_escape();
                if (err) {
                    return err;
                }
                line_count = 32;
            }
            err = output_hexbyte((uint8_t)grey, psWS);
            if (err) {
                return err;
            }
#endif

            bit += (int32_t)bits_per_pixel;
            word >>= bits_per_pixel;
        }

#if !PSSprRLEncode
        err = output_character('\n', psWS);
        if (err) {
            return err;
        }
        err = sprite_check_escape();
        if (err) {
            return err;
        }
#endif

        row -= 32;
    }

#if PSSprRLEncode
    err = sprite_endoutput(ascii85, jobWS, psWS);
    if (err) {
        return err;
    }
#endif
    return nullptr;
}

static _kernel_oserror *sprite_fillboundingbox(uint32_t *colourbounds_base,
                                              uint32_t *colourbounds_entry,
                                              const ColourTrans::Block* table,
                                        const Sprite::Palette& palette,
                                            CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS& jobWS = *(JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;

    _kernel_oserror *err = sprite_setcolour(colourbounds_base, colourbounds_entry,
                                           table, palette, ws);
    if (err) {
        return err;
    }
    err = output_gsave(jobWS, psWS);
    if (err) {
        return err;
    }

    uint32_t entry = *colourbounds_entry;
    int32_t left = (int32_t)(entry >> 24);
    int32_t right = (int32_t)((entry >> 8) & 0xFFu);
    int32_t bottom = (int32_t)((entry >> 16) & 0xFFu);
    int32_t top = (int32_t)(entry & 0xFFu);

    err = sprite_translateby(left, bottom, psWS);
    if (err) {
        return err;
    }

    int32_t height = top - bottom + 1;
    int32_t width_bits = right - left;
    uint32_t log2bpp = psWS.globaltempws.spritePlotting.spritelog2bpp;
    int32_t width_pixels = (width_bits >> (int32_t)log2bpp) + 1;

    err = output_coordpair(width_pixels, height, psWS);
    if (err) {
        return err;
    }
    err = output_immstring("SF ", psWS);
    if (err) {
        return err;
    }
    return output_grestore(jobWS, psWS);
}

static _kernel_oserror *sprite_putplane(const uint8_t *data_base,
                                       const uint8_t *mask_base,
                                       uint32_t *colourbounds_base,
                                       uint32_t *colourbounds_entry,
                                       uint32_t bits_per_pixel,
                                       uint32_t pixel_mask,
                                       Sprite::TransformAction action,
                                       const ColourTrans::Block* table,
                                       const Sprite::Palette& palette,
                                       CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS& jobWS = *(JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;

    _kernel_oserror *err = sprite_setcolour(colourbounds_base, colourbounds_entry,
                                           table, palette, ws);
    if (err) {
        return err;
    }
    err = output_gsave(jobWS, psWS);
    if (err) {
        return err;
    }

    uint32_t pixval = (uint32_t)(colourbounds_entry - colourbounds_base);

    uint32_t entry = *colourbounds_entry;
    int32_t left = (int32_t)(entry >> 24);
    int32_t right = (int32_t)((entry >> 8) & 0xFFu);
    int32_t bottom = (int32_t)((entry >> 16) & 0xFFu);
    int32_t top = (int32_t)(entry & 0xFFu);

    err = sprite_translateby(left, bottom, psWS);
    if (err) {
        return err;
    }

    const uint8_t *data_row = data_base - (bottom * 32);
    const uint8_t *mask_row = mask_base - (bottom * 32);

    int32_t height = top - bottom + 1;
    int32_t width_bits = right - left;
    uint32_t log2bpp = psWS.globaltempws.spritePlotting.spritelog2bpp;
    int32_t width_pixels = (width_bits >> (int32_t)log2bpp) + 1;

    err = output_coordpair(width_pixels, height, psWS);
    if (err) {
        return err;
    }
    err = output_immstring("S1\n", psWS);
    if (err) {
        return err;
    }

    Ascii85 ascii85(jobWS);

#if PSSprRLEncode
    if (jobWS.document().level2()) {
        // Flush bput buffers before ASCII85 encoding.
        if ((err = ascii85.begin()) != nullptr)
            return err;
    }
    psWS.globaltempws.spritePlotting.sprstringlen = 0;
    psWS.globaltempws.spritePlotting.sprrepeatcount = 0;
#endif

    for (int32_t row = 0; row < height; ++row) {
        int32_t x = left;
        int32_t right_limit = right;

        uint32_t data_word = 0;
        uint32_t mask_word = 0;
        int32_t aligned = x & ~31;
        data_word = ((const uint32_t *)(data_row + ((uint32_t)aligned >> 3)))[0];
        mask_word = ((const uint32_t *)(mask_row + ((uint32_t)aligned >> 3)))[0];
        uint32_t shift = (uint32_t)(x & 31);
        data_word >>= shift;
        mask_word >>= shift;

        uint32_t outbits = 0x800000u;
        while (x <= right_limit) {
            if ((x & 31) == 0) {
                data_word = ((const uint32_t *)(data_row + ((uint32_t)x >> 3)))[0];
                mask_word = ((const uint32_t *)(mask_row + ((uint32_t)x >> 3)))[0];
            }

            uint32_t pixel = 0x100u;
            if ((action & Sprite::TransformAction_WideTrans) != 0u) {
                pixel = data_word & pixel_mask;
            } else {
                if ((mask_word & pixel_mask) != 0u) {
                    pixel = data_word & pixel_mask;
                }
            }

            if (pixel == pixval) {
                outbits |= 0x400000u;
            }

            uint32_t carry = outbits & 0x80000000u;
            outbits <<= 1;
            if (carry != 0u) {
                err = sprite_putmaskbyte(&outbits, ascii85, jobWS, psWS);
                if (err) {
                    return err;
                }
            }

            x += (int32_t)bits_per_pixel;
            data_word >>= bits_per_pixel;
            mask_word >>= bits_per_pixel;
        }

        while (1) {
            uint32_t carry = outbits & 0x80000000u;
            outbits <<= 1;
            if (carry != 0u) {
                err = sprite_putmaskbyte(&outbits, ascii85, jobWS, psWS);
                if (err) {
                    return err;
                }
                break;
            }
        }

#if !PSSprRLEncode
        err = output_character('\n', psWS);
        if (err) {
            return err;
        }
        err = sprite_check_escape();
        if (err) {
            return err;
        }
#endif

        data_row -= 32;
        mask_row -= 32;
    }

#if PSSprRLEncode
    err = sprite_endoutput(ascii85, jobWS, psWS);
    if (err) {
        return err;
    }
    return output_grestore(jobWS, psWS);
#else
    return output_grestore(jobWS, psWS);
#endif
}

// Subroutine to output a specified rectangular chunk of a sprite. The chunk
// to be printed has its top right hand corner at (rightEdge, topEdge) and
// is of size (widthPixels,heightPixels).
// The sprite pointed to by 'spritehandle' is suitable as a place into
// which to copy the chunk to be plotted.
static _kernel_oserror *sprite_putchunk(const Sprite::Selector& sprite,
                                        const Sprite::Info& info,
                                       int32_t right_edge,
                                       int32_t top_edge,
                                       int32_t width_pixels, // of chunk
                                       OS::Mode spriteMode,
                                        const ColourTrans::Block* table,
                                        const Sprite::Palette& palette,
                                       Sprite::PlotAction action,
                                       int32_t height_pixels, // of chunk
                                       CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS& jobWS = *(JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    int colour_count = 0;

    // Convert R3,R4 to bottom left corner of chunk.
    int32_t left = right_edge - width_pixels;
    int32_t bottom = top_edge - height_pixels;

    // The next major step is to transfer a copy of the chunk concerned to the
    // sprite pointed to by 'spriteaddress'

    // Negate the bottom left corner and convert it to OS co-ordinates (this is
    // the position at which we want to plot the given sprite in the one pointed
    // at by 'spritehandle').
    //
    // Here we must allow for the altered source origin brought about by
    // source clipping.  Simply subtract this offset from the bottom-left
    // position in R3,R4.  Note that this is only used for obtaining the source data -
    // the real values of R3,R4 have been pushed.
    int32_t x = -left - jobWS.document().sourceClipX();
    int32_t y = -bottom - jobWS.document().sourceClipY();

    _kernel_oserror *err;

    uint32_t xEigF, yEigF;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_XEigFactor, xEigF)) != nullptr)
        return err;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_YEigFactor, yEigF)) != nullptr)
        return err;

    x <<= (int32_t)xEigF;
    y <<= (int32_t)yEigF;

    // Switch output to the sprite pointed to by 'spritehandle'
    Sprite::Header *hdr = psWS.globaltempws.spritePlotting.spriteaddress;
    Sprite::Selector tmp(&psWS.sprarea.area, hdr);

    Sprite::VDUContext& context = psWS.globaltempws.spritePlotting.oldspritestate;
    if ((err = Sprite::xswitchOutputToSprite(tmp, nullptr, context)) != nullptr)
        return err;

    // Plot the given chunk's data.
#ifdef Medusa
#else
    if ((err = Sprite::xputSpriteUserCoords(sprite, x, y, 0)) != nullptr)
        goto sprite_putchunk_restore;
#endif

    if ((action & Sprite::PlotAction_Mask) != OS::GCOLAction_Source) {
        // no need to restore to this as we restore to the previous one.
        Sprite::VDUContext tmpContext;

#ifdef Medusa
        Sprite::Selector msk(&psWS.sprarea.area, psWS.spritemskaddress);

        if ((err = Sprite::xswitchOutputToSprite(msk, nullptr, tmpContext)) != nullptr)
            goto sprite_putchunk_restore;
#else
        if ((err = OSSpriteOp::xswitchOutputToSprite(tmp, nullptr, tmpContext)) != nullptr)
            goto sprite_putchunk_restore;
#endif

        if ((err = XOS_WriteI(16u)) != nullptr)
            goto sprite_putchunk_restore;
        if ((err = XOS_WriteI(18u)) != nullptr)
            goto sprite_putchunk_restore;
        if ((err = XOS_WriteI(4u)) != nullptr)
            goto sprite_putchunk_restore;
        if ((err = XOS_WriteI(128u)) != nullptr)
            goto sprite_putchunk_restore;

        if ((err = Sprite::xplotMaskScaled(tmp, x, y)) != nullptr)
            goto sprite_putchunk_restore;
    }

sprite_putchunk_restore:
    _kernel_oserror* restoreErr = context.restore();
    if (err)
        return err;
    if (restoreErr)
        return restoreErr;

    uint32_t log2bpc;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPC, log2bpc)) != nullptr)
        return err;

    int32_t left_bits = left << (int32_t)log2bpc;
    int32_t width_bits = width_pixels << (int32_t)log2bpc;

    uint32_t log2bpp;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPP, log2bpp)) != nullptr)
        return err;

    psWS.globaltempws.spritePlotting.spritelog2bpp = log2bpp;
    uint32_t bits_per_pixel = 1u << log2bpp;
    uint32_t pixel_mask = bits_per_pixel >= 32u ? 0xFFFFFFFFu : ((1u << bits_per_pixel) - 1u);

    err = output_gsave(jobWS, psWS);
    if (err) {
        return err;
    }
    err = sprite_translateby(left_bits, bottom, psWS);
    if (err) {
        return err;
    }

    uint32_t *colourbounds = psWS.colourbounds;
#if PSSprUseBBoxes
    uint32_t init = 0xFFFF0000u;
#else
    uint32_t init = 0x00FF0000u;
#endif
    for (int i = 0x100; i >= 0; --i) {
        colourbounds[i] = init;
    }

    const Sprite::HeaderView header = hdr;
    const uint8_t* image_base = header.imagePtr();
    const uint8_t* mask_base = header.maskPtr();
    if (mask_base == nullptr)
        mask_base = image_base;
    image_base += 63 * 32;
    mask_base += 63 * 32;

    uint32_t analysis_flags = (((action & Sprite::TransformAction_Mask) ^ Sprite::TransformAction_Mask) << 13);
    analysis_flags |= (pixel_mask << 24);

#if !PSSprUseBBoxes
    uint32_t chunk_boundary = (uint32_t)((height_pixels - 1) +
                                         ((uint32_t)width_bits << 8) -
                                         ((uint32_t)bits_per_pixel << 8));
#endif

    const uint8_t *row_data = image_base - (height_pixels - 1) * 32;
    const uint8_t *row_mask = mask_base - (height_pixels - 1) * 32;

    for (int32_t y = height_pixels - 1; y >= 0; --y) {
        const uint32_t *data_word_ptr = (const uint32_t *)row_data;
        const uint32_t *mask_word_ptr = (const uint32_t *)row_mask;
        uint32_t data_word = 0;
        uint32_t mask_word = 0;
        int32_t x = 0;

        while (x < width_bits) {
            if ((x & 31) == 0) {
                data_word = *data_word_ptr++;
                mask_word = *mask_word_ptr++;
            }

            uint32_t pixel;
            if ((analysis_flags & 0x10000u) == 0u && (mask_word & pixel_mask) == 0u) {
                pixel = 0x100u;
            } else {
                pixel = data_word & pixel_mask;
            }

#if PSSprUseBBoxes
            uint8_t *bounds = (uint8_t *)colourbounds + (pixel << 2);
            if (y > bounds[0]) {
                bounds[0] = (uint8_t)y;
            }
            if (x > bounds[1]) {
                bounds[1] = (uint8_t)x;
            }
            if (y < bounds[2]) {
                bounds[2] = (uint8_t)y;
            }
            if (x < bounds[3]) {
                bounds[3] = (uint8_t)x;
            }
#else
            colourbounds[pixel] = chunk_boundary;
#endif

            data_word = sprite_ror(data_word, bits_per_pixel);
            mask_word = sprite_ror(mask_word, bits_per_pixel);
            x += (int32_t)bits_per_pixel;
        }

        row_data += 32;
        row_mask += 32;
    }

    if ((colourbounds[0x100] & 0x00800000u) == 0u) {
        goto sprite_putchunk_colourbycolour;
    }

    colour_count = 0;
    for (int i = 0xFF; i >= 0; --i) {
        if ((colourbounds[i] & 0x00800000u) == 0u) {
            colour_count += 1;
        }
    }

#if PSSprColLimit >= 256
#if !PSSprFillChunk
    if (colour_count != 1) {
        goto sprite_putchunk_colourbycolour;
    }
#endif
    goto sprite_putchunk_fillandcols;
#else
    if (colour_count == 1) {
        goto sprite_putchunk_fillandcols;
    }

    if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) != 0) {
#if PSSprFillChunk
        goto sprite_putchunk_fillandcols;
#else
        goto sprite_putchunk_colourbycolour;
#endif
    }

    if (colour_count < PSSprColLimit) {
#if PSSprFillChunk
        goto sprite_putchunk_fillandcols;
#else
        goto sprite_putchunk_colourbycolour;
#endif
    }

    err = sprite_putchunk_allatonce(image_base, width_bits, bits_per_pixel,
                                    table, palette, pixel_mask, height_pixels,
                                core_job_ws, jobWS, psWS);
    if (err) {
        return err;
    }
    return output_grestore(jobWS, psWS);
#endif

sprite_putchunk_fillandcols: {
        uint32_t *skip_entry = nullptr;
#if PSSprFillChunk && PSSprUseBBoxes
        uint32_t best_area = 0u;
        uint32_t *best_ptr = nullptr;
        for (int i = 0x100; i >= 0; --i) {
            uint32_t entry = colourbounds[i];
            uint32_t low_y = (entry >> 16) & 0xFFu;
            uint32_t high_y = entry & 0xFFu;
            int32_t height = (int32_t)high_y - (int32_t)low_y;
            if (height < 0) {
                continue;
            }
            height += 1;
            uint32_t low_x = entry >> 24;
            uint32_t high_x = (entry >> 8) & 0xFFu;
            int32_t width_bits_local = (int32_t)high_x - (int32_t)low_x;
            int32_t width_bytes = (width_bits_local >> 3) + 1;
            uint32_t area = (uint32_t)width_bytes * (uint32_t)height;
            if (best_ptr == nullptr || area >= best_area) {
                best_area = area;
                best_ptr = &colourbounds[i];
            }
        }
        if (best_ptr != nullptr) {
            err = sprite_fillboundingbox(colourbounds, best_ptr, table, palette, ws);
            if (err) {
                return err;
            }
            skip_entry = best_ptr;
        }
#else
        for (int i = 0x100; i >= 0; --i) {
            if ((colourbounds[i] & 0x00800000u) == 0u) {
                err = sprite_fillboundingbox(colourbounds, &colourbounds[i], table, palette, ws);
                if (err) {
                    return err;
                }
                skip_entry = &colourbounds[i];
                break;
            }
        }
#endif

        for (int i = 0xFF; i >= 0; --i) {
            uint32_t *entry_ptr = &colourbounds[i];
            if (entry_ptr == skip_entry) {
                continue;
            }
            if ((*entry_ptr & 0x00800000u) != 0u) {
                continue;
            }
            err = sprite_putplane(image_base, mask_base, colourbounds,
                                  entry_ptr, bits_per_pixel, pixel_mask,
                                  analysis_flags, table, palette, ws);
            if (err) {
                return err;
            }
        }
        return output_grestore(jobWS, psWS);
    }

sprite_putchunk_colourbycolour:
    for (int i = 0xFF; i >= 0; --i) {
        uint32_t *entry_ptr = &colourbounds[i];
        if ((*entry_ptr & 0x00800000u) != 0u) {
            continue;
        }
        err = sprite_putplane(image_base, mask_base, colourbounds,
                              entry_ptr, bits_per_pixel, pixel_mask,
                              analysis_flags, table, palette, ws);
        if (err) {
            return err;
        }
    }
    return output_grestore(jobWS, psWS);
}

static _kernel_oserror *sprite_maskchunk(const Sprite::Selector& sprite,
                                        int32_t right_edge,
                                        int32_t top_edge,
                                        int32_t width_pixels,
                                        OS::Mode spriteMode,
                                        bool mask_exists,
                                        int32_t height_pixels,
                                        CoreWS& ws)
{
    // FIXME: Check with comments in Sprite.s (and copy them here!)
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS& jobWS = *(JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror* err;

    int32_t left = right_edge - width_pixels;
    int32_t bottom = top_edge - height_pixels;

    if (!mask_exists) {
        uint32_t log2bpc;
        if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPC, log2bpc)) != nullptr)
            return err;

        int32_t left_bits = left << (int32_t)log2bpc;
        int32_t width_bits = width_pixels << (int32_t)log2bpc;

        uint32_t log2bpp;
        if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPP, log2bpp)) != nullptr)
            return err;

        psWS.globaltempws.spritePlotting.spritelog2bpp = log2bpp;

        if ((err = output_gsave(jobWS, psWS)) != nullptr)
            return err;
        if ((err = sprite_translateby(left_bits, bottom, psWS)) != nullptr)
            return err;

        int32_t width_pix = width_bits >> (int32_t)log2bpp;

        if ((err = output_coordpair(width_pix, height_pixels, psWS)) != nullptr)
            return err;
        if ((err = output_immstring("SF ", psWS)) != nullptr)
            return err;

        return output_grestore(jobWS, psWS);
    }

    int32_t plot_x = -left - jobWS.document().sourceClipX();
    int32_t plot_y = -bottom - jobWS.document().sourceClipY();

    uint32_t xEigF, yEigF;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_XEigFactor, xEigF)) != nullptr)
        return err;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_YEigFactor, yEigF)) != nullptr)
        return err;

    plot_x <<= (int32_t)xEigF;
    plot_y <<= (int32_t)yEigF;

    // Transfer the mask data. Technique: switch output to the mask of the sprite
    //  pointed to by 'spriteaddress'. Clear it to zeroes, then plot the mask of
    // the given sprite, using the inverting action.
    Sprite::VDUContext& saveContext = psWS.globaltempws.spritePlotting.oldspritestate;
    Sprite::Area* spriteArea = &psWS.sprarea.area;

#if Medusa
    Sprite::Header* spriteHeader = psWS.spritemskaddress;
    Sprite::Selector selector(spriteArea, spriteHeader);
    if ((err = Sprite::xswitchOutputToSprite(selector, nullptr, saveContext)) != nullptr)
        return err;
#else
    Sprite::Header* spriteHeader = psWS.globaltempws.spritePlotting.spriteaddress;
    Sprite::Selector selector(spriteArea, spriteHeader);
    if ((err = OSSpriteOp::xswitchOutputToMask(selector, nullptr, saveContext)) != nullptr)
        return err;
#endif

    // Current background must be zeroes after the output switch, so we can do a CLG immediately
    if ((err = XOS_WriteI(16u)) != nullptr)
        goto sprite_maskchunk_restore;
    if ((err = XOS_WriteI(18u)) != nullptr) // Set inverting background
        goto sprite_maskchunk_restore;
    if ((err = XOS_WriteI(4u)) != nullptr)
        goto sprite_maskchunk_restore;
    if ((err = XOS_WriteI(128u)) != nullptr)
        goto sprite_maskchunk_restore;

    // Plot this sprite's mask, with no scaling.
    if ((err = Sprite::xplotMaskScaled(sprite, plot_x, plot_y)) != nullptr)
        goto sprite_maskchunk_restore;

sprite_maskchunk_restore:
    _kernel_oserror* restore_err = saveContext.restore();
    if (err)
        return err;
    if (restore_err)
        return restore_err;

    uint32_t log2bpc;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPC, log2bpc)) != nullptr)
        return err;

    int32_t left_bits = left << log2bpc;
    int32_t width_bits = width_pixels << log2bpc;

    // To interpret colours in the data, we need this form of Log2(bits/pixel)
    uint32_t log2bpp;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPP, log2bpp)) != nullptr)
        return err;
    psWS.globaltempws.spritePlotting.spritelog2bpp = log2bpp;

    if ((err = output_gsave(jobWS, psWS)) != nullptr)
        return err;
    if ((err = sprite_translateby(left_bits, bottom, psWS)) != nullptr)
        return err;

    // The next step is to scan the chunk we are to plot, to find interesting
    // information about the non-zero mask pixels.

#if Medusa
    const Sprite::HeaderView header = psWS.spritemskaddress;
    // The mask data is actually in the image
    const uint8_t* maskBase = header.imagePtr();
#else
    const Sprite::HeaderView header = psWS.globaltempws.spritePlotting.spriteaddress;
    // Get transparency mask pointer.
    const uint8_t *maskBase = header.maskPtr();
#endif

    // Adjust pointer for origin at bottom left.
    maskBase += 63 * 32;

    // Calculate bits/pixel and pixel mask.
    uint32_t bpp = 1u << log2bpp;
    uint32_t pixel_mask = (1u << bpp) - 1;

#if PSSprUseBBoxes
    // Now do the analysis: we want the bounding box and information about
    // whether transparent pixels exist.
    //   Important register contents are:
    // R0:      address of sprite mask.
    // R1:      (will be used for high X).
    // R2:      (will be used for high Y).
    // R3:      (will be used for low X).
    // R4:      (will be used for low Y).
    // R5:      width of the chunk in bits.
    // R6:      bits/pixel.
    // R7:      (will be used to indicate existence of a transparent pixel).
    // R8:      pixel mask.
    // R9:      height of the chunk in pixels.
    // R10-R12: file handle and workspace pointers.

    int32_t high_x = 0;
    int32_t high_y = 0;
    int32_t low_x = 0xFF;
    int32_t low_y = 0xFF;
    uint32_t transparent = 0;

    const uint8_t *row_mask = maskBase - (height_pixels - 1) * 32;
    for (int32_t y = height_pixels - 1; y >= 0; --y) {
        const uint32_t *mask_word_ptr = (const uint32_t *)row_mask;
        uint32_t mask_word = 0;
        int32_t x = 0;
        while (x < width_bits) {
            if ((x & 31) == 0) {
                mask_word = *mask_word_ptr++;
            }
            if ((mask_word & pixel_mask) == 0u) {
                transparent = 1u;
            } else {
                if (y > high_y) {
                    high_y = y;
                }
                if (x > high_x) {
                    high_x = x;
                }
                if (y < low_y) {
                    low_y = y;
                }
                if (x < low_x) {
                    low_x = x;
                }
            }
            mask_word = sprite_ror(mask_word, bpp);
            x += (int32_t)bpp;
        }
        row_mask += 32;
    }

    if (high_x < low_x) {
        return output_grestore(jobWS, psWS);
    }

    int32_t box_left = low_x;
    int32_t box_right = high_x;
    int32_t box_bottom = low_y;
    int32_t box_top = high_y;
#else
    // Now do the analysis: we want information about whether tranparent and
    // non-transparent pixels exist. This code also sets up a fake bounding box in
    // R1-R4 to fit in with the optimised case above.
    //   Important register contents are:
    // R0:      address of sprite mask.
    // R1:      (will be used to indicate existence of a non-transparent pixel).
    // R5:      width of the chunk in bits.
    // R6:      bits/pixel.
    // R7:      (will be used to indicate existence of a transparent pixel).
    // R8:      pixel mask.
    // R9:      height of the chunk in pixels.
    // R10-R12: file handle and workspace pointers.

    uint32_t transparent = 0;
    uint32_t opaque = 0;
    int32_t y = height_pixels - 1;
    const uint8_t *row_mask = maskBase - y * 32;
    while (y >= 0 && !(transparent && opaque)) {
        const uint32_t *mask_word_ptr = (const uint32_t *)row_mask;
        uint32_t mask_word = 0;
        int32_t x = 0;
        while (x < width_bits && !(transparent && opaque)) {
            if ((x & 31) == 0) {
                mask_word = *mask_word_ptr++;
            }
            if ((mask_word & pixel_mask) == 0u) {
                transparent = 1u;
            } else {
                opaque = 1u;
            }
            mask_word = sprite_ror(mask_word, bpp);
            x += (int32_t)bpp;
        }
        row_mask += 32;
        y -= 1;
    }
    if (opaque == 0u) {
        return output_grestore(jobWS, psWS);
    }
    int32_t box_left = 0;
    int32_t box_bottom = 0;
    int32_t box_right = width_bits - (int32_t)bpp;
    int32_t box_top = height_pixels - 1;
#endif

    err = sprite_translateby(box_left, box_bottom, psWS);
    if (err) {
        return err;
    }

    const uint8_t *mask_row = maskBase - (box_bottom * 32);
    int32_t height = box_top - box_bottom + 1;
    int32_t width_pix = ((box_right - box_left) >> (int32_t)log2bpp) + 1;

    err = output_coordpair(width_pix, height, psWS);
    if (err) {
        return err;
    }

    if (transparent == 0u) {
        err = output_immstring("SF ", psWS);
        if (err) {
            return err;
        }
        return output_grestore(jobWS, psWS);
    }

    err = output_immstring("S1\n", psWS);
    if (err) {
        return err;
    }

    Ascii85 ascii85(jobWS);

#if PSSprRLEncode
    if (jobWS.document().level2()) {
        // Flush bput buffers before ASCII85 encoding.
        if ((err = ascii85.begin()) != nullptr)
            return err;
    }
    psWS.globaltempws.spritePlotting.sprstringlen = 0;
    psWS.globaltempws.spritePlotting.sprrepeatcount = 0;
#endif

    for (int32_t row = 0; row < height; ++row) {
        int32_t x = box_left;
        int32_t right_limit = box_right;
        uint32_t mask_word = 0;
        int32_t aligned = x & ~31;
        mask_word = ((const uint32_t *)(mask_row + ((uint32_t)aligned >> 3)))[0];
        uint32_t shift = (uint32_t)(x & 31);
        mask_word >>= shift;

        uint32_t outbits = 0x800000u;
        while (x <= right_limit) {
            if ((x & 31) == 0) {
                mask_word = ((const uint32_t *)(mask_row + ((uint32_t)x >> 3)))[0];
            }
            if ((mask_word & pixel_mask) != 0u) {
                outbits |= 0x400000u;
            }

            uint32_t carry = outbits & 0x80000000u;
            outbits <<= 1;
            if (carry != 0u) {
                err = sprite_putmaskbyte(&outbits, ascii85, jobWS, psWS);
                if (err) {
                    return err;
                }
            }

            x += (int32_t)bpp;
            mask_word >>= bpp;
        }

        while (1) {
            uint32_t carry = outbits & 0x80000000u;
            outbits <<= 1;
            if (carry != 0u) {
                err = sprite_putmaskbyte(&outbits, ascii85, jobWS, psWS);
                if (err) {
                    return err;
                }
                break;
            }
        }

#if !PSSprRLEncode
        err = output_character('\n', psWS);
        if (err) {
            return err;
        }
        err = sprite_check_escape();
        if (err) {
            return err;
        }
#endif

        mask_row -= 32;
    }

#if PSSprRLEncode
    err = sprite_endoutput(ascii85, jobWS, psWS);
    if (err) {
        return err;
    }
#endif
    return output_grestore(jobWS, psWS);
}

_kernel_oserror *sprite_commonoutput(const Sprite::Selector& sprite,
                                     const Sprite::Info& spriteInfo,
                                     int32_t width_pixels,
                                     int32_t height_pixels,
                                     const ColourTrans::Block* table,
                                     const Sprite::Palette& palette,
                                    Sprite::PlotAction action,
                                    uint32_t log2bpc,
                                    CoreWS& ws)
{
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = sprite_createtempsprite(spriteInfo.mode(), log2bpc, psWS);
    if (err) {
        return err;
    }

    int32_t remaining_width = width_pixels;
    int32_t remaining_height = height_pixels;
    int32_t chunk_width = (int32_t)(0x100u >> log2bpc);

    while (remaining_width > 0) {
        int32_t width = remaining_width < chunk_width ? remaining_width : chunk_width;
        int32_t height = remaining_height;
        while (height > 0) {
            int32_t chunk_height = height < 64 ? height : 64;
            err = sprite_putchunk(sprite, spriteInfo,
                                  remaining_width, height, width, spriteInfo.mode().toNumber(),
                                  table, palette, action, chunk_height,
                                  ws);
            if (err) {
                return err;
            }
            height -= chunk_height;
        }
        remaining_width -= width;
    }

    return nullptr;
}

_kernel_oserror *sprite_mask_commonoutput(const Sprite::Selector& sprite,
                                          const Sprite::Info& spriteInfo,
                                         int32_t width_pixels,
                                         int32_t height_pixels,
                                         uint32_t log2bpc,
                                         CoreWS& ws)
{
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = sprite_createtempsprite(spriteInfo.mode().toNumber(), log2bpc, psWS);
    if (err) {
        return err;
    }

    int32_t remaining_width = width_pixels;
    int32_t remaining_height = height_pixels;
    int32_t chunk_width = (int32_t)(0x100u >> log2bpc);

    while (remaining_width > 0) {
        int32_t width = remaining_width < chunk_width ? remaining_width : chunk_width;
        int32_t height = remaining_height;
        while (height > 0) {
            int32_t chunk_height = height < 64 ? height : 64;
            err = sprite_maskchunk(sprite,
                                   remaining_width, height, width, spriteInfo.mode().toNumber(),
                                   spriteInfo.hasMask(), chunk_height,
                                   ws);
            if (err) {
                return err;
            }
            height -= chunk_height;
        }
        remaining_width -= width;
    }

    return nullptr;
}

_kernel_oserror *sprite_put(const Sprite::Selector& sprite,
                           int32_t x,
                           int32_t y,
                           Sprite::PlotAction gcolAction,
                           const int32_t *scale,
                            const ColourTrans::Block* table,
                           CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS& jobWS = *(JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err;
    bool useMask = !!(gcolAction & Sprite::PlotAction_UseMask);
    Sprite::PlotAction action =
        Sprite::PlotAction(gcolAction & Sprite::PlotAction_GCOLMask);

    const int32_t* scale_factors = nullptr;

    Sprite::Palette palette;
    Sprite::Info spriteInfo;

    uint32_t log2bpc = 0;

    if (table == (ColourTrans::Block*)-1)
        table = nullptr;

#if Medusa
    ColourTransBlock32K colourTrans32K(psWS.m_colourTransAnchor);
#endif

    jobWS.document().clearSourceClip();

    AutoPassthrough autoPT(ws, Passthrough_Sprite);

#if PSCoordSpeedUps
    err = ensure_OScoords(jobWS, psWS);
    if (err) {
        goto sprite_put_cleanup;
    }
#endif
    err = output_gsave(jobWS, psWS);
    if (err) {
        goto sprite_put_cleanup;
    }

    err = sprite_translateby(x, y, psWS);
    if (err) {
        goto sprite_put_cleanup;
    }

    scale_factors = scale;

    if ((err = sprite_checkR5bit4(sprite, gcolAction, palette)) != nullptr)
        goto sprite_put_cleanup;

    if ((err = spriteInfo.get(sprite)) != nullptr)
        goto sprite_put_cleanup;

    if (spriteInfo.width() == 0 || spriteInfo.height() == 0) {
        err = output_grestore(jobWS, psWS);
        goto sprite_put_cleanup;
    }

    if (!spriteInfo.hasMask())
        useMask = false;

    if ((gcolAction & Sprite::PlotAction_GCOLMask) != OS::GCOLAction_Source) {
        err = output_grestore(jobWS, psWS);
        goto sprite_put_cleanup;
    }

#if Medusa
    {
        uint32_t log2bpp;
        if ((err = OS::xreadModeVariable(spriteInfo.mode().toNumber(),
                                         OS::ModeVar_Log2BPP, log2bpp)) != nullptr)
            goto sprite_put_cleanup;

        if (log2bpp == 4u || log2bpp == 5u) {
            // It's a 16bpp or 32bpp sprite.

            if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) != 0u) {
                err = sprite_scaling(spriteInfo.mode().toNumber(),
                                     scale_factors, core_job_ws, psWS, nullptr);
                if (err) {
                    goto sprite_put_cleanup;
                }
                if (log2bpp == 5u) {
                    err = sprite_output32bpp(sprite, spriteInfo,
                                             (int32_t)spriteInfo.width(),
                                             (int32_t)spriteInfo.height(),
                                             useMask, jobWS, psWS);
                } else {
                    err = sprite_output16bpp(sprite, spriteInfo,
                                             (int32_t)spriteInfo.width(),
                                             (int32_t)spriteInfo.height(),
                                             useMask, jobWS, psWS);
                }
                {
                    _kernel_oserror *grestore_err = output_grestore(jobWS, psWS);
                    if (!err) {
                        err = grestore_err;
                    }
                }
                goto sprite_put_cleanup;
            }
            
            // If output is destined for a monochrome printer, fudge the sprite mode
            Sprite::ModeWord modeWord(spriteInfo.mode());

            if ((err = colourTrans32K.makeColourTable(modeWord)) != nullptr)
                goto sprite_put_cleanup;

            table = &colourTrans32K;

            Sprite::ModeWord greyMode(medusa_same_dpi_g256_mode(modeWord));

            spriteInfo.setMode(greyMode);
        }
    }
#endif

    err = sprite_scaling(spriteInfo.mode(), scale_factors, core_job_ws, psWS, &log2bpc);
    if (err) {
        goto sprite_put_cleanup;
    }

    if (useMask) {
        action = Sprite::PlotAction(action | Sprite::PlotAction_UseMask);
    }

    err = sprite_commonoutput(sprite, spriteInfo,
                              spriteInfo.width(), spriteInfo.height(),
                              table, palette, action, log2bpc,
                              ws);
    if (err) {
        goto sprite_put_cleanup;
    }

    err = output_grestore(jobWS, psWS);

sprite_put_cleanup:
    // colourTrans32K will be auto-freed.
    // autoPT will be auto-freed.

    return err;
}

_kernel_oserror *sprite_mask(const Sprite::Selector& sprite,
                            int32_t x,
                            int32_t y,
                            uint32_t gcol_action,
                            const int32_t *scale,
                            const ColourTrans::Block* table,
                            CoreWS& ws)
{
    _kernel_oserror *err;

    CoreJobWS *core_job_ws = ws.currentws;
    (void)gcol_action;
    (void)table;
    JobWS& jobWS = *(JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    uint32_t log2bpc = 0;

    Sprite::Info spriteInfo;

    jobWS.document().clearSourceClip();

    AutoPassthrough autoPT(ws, Passthrough_Sprite);

#if PSCoordSpeedUps
    err = ensure_OScoords(jobWS, psWS);
    if (err) {
        goto sprite_mask_cleanup;
    }
    err = colour_ensure(ws);
    if (err) {
        goto sprite_mask_cleanup;
    }
#endif
    err = output_gsave(jobWS, psWS);
    if (err) {
        goto sprite_mask_cleanup;
    }

    err = sprite_translateby(x, y, psWS);
    if (err) {
        goto sprite_mask_cleanup;
    }

    if ((err = spriteInfo.get(sprite)) != nullptr)
        goto sprite_mask_cleanup;
        
    if (spriteInfo.width() == 0 || spriteInfo.height() == 0) {
        err = output_grestore(jobWS, psWS);
        goto sprite_mask_cleanup;
    }

    if ((err = sprite_scaling(spriteInfo.mode().toNumber(),
                              scale, core_job_ws, psWS, &log2bpc)) != nullptr)
        goto sprite_mask_cleanup;

    if ((err = sprite_mask_commonoutput(sprite, spriteInfo,
                                        spriteInfo.width(), spriteInfo.height(),
                                        log2bpc, ws)) != nullptr)
        goto sprite_mask_cleanup;

    err = output_grestore(jobWS, psWS);

sprite_mask_cleanup:
    // autoPT will be auto-freed.
    return err;
}

_kernel_oserror *sprite_put(uint32_t reason,
                            const Sprite::Selector& sprite,
                            int32_t x,
                            int32_t y,
                            uint32_t gcolAction,
                            const int32_t *scale,
                            const ColourTrans::Block* table,
                            int32_t handle,
                            CoreWS& ws)
{
    (void)reason;
    (void)handle;
    return sprite_put(sprite, x, y, Sprite::PlotAction(gcolAction),
                      scale, table, ws);
}

_kernel_oserror *sprite_mask(uint32_t reason,
                             const Sprite::Selector& sprite,
                             int32_t x,
                             int32_t y,
                             uint32_t gcolAction,
                             const int32_t *scale,
                             const ColourTrans::Block* table,
                             int32_t handle,
                             CoreWS& ws)
{
    (void)reason;
    (void)handle;
    return sprite_mask(sprite, x, y, gcolAction, scale, table, ws);
}
