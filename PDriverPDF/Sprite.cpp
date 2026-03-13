#include "Core/PDriver.h"

#include "Sprite.h"
#include "Colour.h"
#include "GlobalWS.h"
#include "JobWS.h"
#include "PDriverPDF.h"
#include "Private.h"

#include "Common/ColTrans.h"
#include "Common/Sprite.h"

#include "Core/Colour.h"
#include "Core/ColTrans.h"
#include "Core/Constants.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <stddef.h>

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

static _kernel_oserror *sprite_inline_begin(int32_t width,
                                           int32_t height,
                                        PDriverWS& psWS)
{
    _kernel_oserror *err = output_immstring("BI\n/W ", psWS);
    if (err) {
        return err;
    }
    err = output_number(width, psWS);
    if (err) {
        return err;
    }
    err = output_immstring(" /H ", psWS);
    if (err) {
        return err;
    }
    err = output_number(height, psWS);
    if (err) {
        return err;
    }
    return output_immstring(" /CS /RGB /BPC 8 /F /AHx\nID\n", psWS);
}

static _kernel_oserror *sprite_inline_end(PDriverWS& psWS)
{
    return output_immstring(">\nEI\n", psWS);
}

static _kernel_oserror *sprite_inline_mask_begin(int32_t width,
                                                int32_t height,
                                            PDriverWS& psWS)
{
    _kernel_oserror *err = output_immstring("BI\n/W ", psWS);
    if (err) {
        return err;
    }
    err = output_number(width, psWS);
    if (err) {
        return err;
    }
    err = output_immstring(" /H ", psWS);
    if (err) {
        return err;
    }
    err = output_number(height, psWS);
    if (err) {
        return err;
    }
    return output_immstring(" /BPC 1 /IM true /F /AHx\nID\n", psWS);
}

static uint32_t sprite_ror(uint32_t value, uint32_t shift) {
    shift &= 31u;
    if (shift == 0u) {
        return value;
    }
    return (value >> shift) | (value << (32u - shift));
}

static _kernel_oserror *sprite_translateby(int32_t dx,
                                          int32_t dy,
                                        PDriverWS& psWS)
{
    if ((dx | dy) == 0)
        return nullptr;

    _kernel_oserror *err = output_numberspace(1, psWS);
    if (err)
        return err;

    if ((err = output_numberspace(0, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(0, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(1, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(dx, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(dy, psWS)) != nullptr)
        return err;
    return output_immstring("cm\n", psWS);
}

static _kernel_oserror *sprite_output32bpp_inline(const Sprite::ResolvedSelector& sprite,
                                                  const Sprite::Info& spriteInfo,
                                                 bool useMask,
                                                 JobWS& jobWS,
                                                 PDriverWS& psWS)
{
    _kernel_oserror *err;
    
    const Sprite::HeaderView hdr = sprite.header();
    const uint8_t* image = hdr.imagePtr();
    const uint8_t* mask = nullptr;

    if (useMask)
        mask = hdr.maskPtr();

    uint32_t image_row_bytes = hdr.rowBytes();

    uint32_t modeFlags;
    if ((err = OS::xreadModeVariable(hdr.mode(), OS::ModeVar_ModeFlags,
                                     modeFlags)) != nullptr)
        return err;

    modeFlags &= ModeFlag_DataFormatFamily_Mask | ModeFlag_DataFormatSub_RGB;

    uint32_t mask_row_bytes = 0;
    if (mask)
        mask_row_bytes = ((spriteInfo.width() + 31u) >> 5) * 4u;

    uint32_t row_index = hdr.height() - 1 - (uint32_t)jobWS.sourceclip_y;
    image += row_index * image_row_bytes;
    if (mask) {
        mask += row_index * mask_row_bytes;
    }

    err = sprite_inline_begin(spriteInfo.width(), spriteInfo.height(), psWS);
    if (err) {
        return err;
    }

    int line_bytes = 0;

    for (uint32_t row = 0; row < spriteInfo.height(); ++row) {
        err = sprite_check_escape();
        if (err) {
            return err;
        }

        uint32_t pixel_index = (uint32_t)jobWS.sourceclip_x;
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

        for (uint32_t col = 0; col < spriteInfo.width(); ++col) {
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

            err = output_hexbyte((uint8_t)(pixel & 0xFFu), psWS);
            if (err) {
                return err;
            }
            err = output_hexbyte((uint8_t)((pixel >> 8) & 0xFFu), psWS);
            if (err) {
                return err;
            }
            err = output_hexbyte((uint8_t)((pixel >> 16) & 0xFFu), psWS);
            if (err) {
                return err;
            }

            line_bytes += 3;
            if (line_bytes >= 96) {
                err = output_character('\n', psWS);
                if (err) {
                    return err;
                }
                line_bytes = 0;
            }

            pixel_index++;
            if (mask && (pixel_index & 31u) == 0u) {
                mask_word = *(const uint32_t *)mask_ptr;
                mask_ptr += 4;
            }
        }

        image -= image_row_bytes;
        if (mask) {
            mask -= mask_row_bytes;
        }
    }

    if (line_bytes != 0) {
        err = output_character('\n', psWS);
        if (err) {
            return err;
        }
    }

    return sprite_inline_end(psWS);
}

static _kernel_oserror *sprite_output16bpp_inline(const Sprite::ResolvedSelector& sprite,
                                                  const Sprite::Info& spriteInfo,
                                                  bool useMask,
                                                  JobWS& jobWS,
                                                  PDriverWS& psWS)
{
    _kernel_oserror *err;
 
    const Sprite::HeaderView hdr = sprite.header();
    const uint8_t* image = hdr.imagePtr();
    const uint8_t* mask = nullptr;

    if (useMask)
        mask = hdr.maskPtr();

    uint32_t image_row_bytes = hdr.rowBytes();

    uint32_t modeFlags;
    if ((err = OS::xreadModeVariable(hdr.mode(), OS::ModeVar_ModeFlags, modeFlags)) != nullptr)
        return err;

    uint32_t nColour;
    if ((err = OS::xreadModeVariable(hdr.mode(), OS::ModeVar_NColour, nColour)) != nullptr)
        return err;

    nColour++;
    if (nColour == 65536u && (modeFlags & ModeFlag_FullPalette) != 0u) {
        nColour >>= 1;
    }

    uint32_t (*map_fn)(uint32_t, int) = sprite_map565;
    if (nColour < 32768u) {
        map_fn = sprite_map444;
    } else if (nColour == 32768u) {
        map_fn = sprite_map555;
    }
    int rgb = (modeFlags & ModeFlag_DataFormatSub_RGB) != 0u;

    uint32_t mask_row_bytes = 0;
    if (mask)
        mask_row_bytes = ((spriteInfo.width() + 31u) >> 5) * 4u;

    uint32_t row_index = hdr.height() - 1 - (uint32_t)jobWS.sourceclip_y;
    image += row_index * image_row_bytes;
    if (mask) {
        mask += row_index * mask_row_bytes;
    }

    if ((err = sprite_inline_begin(spriteInfo.width(), spriteInfo.height(), psWS)) != nullptr)
        return err;

    int line_bytes = 0;

    for (uint32_t row = 0; row < spriteInfo.height(); ++row) {
        err = sprite_check_escape();
        if (err) {
            return err;
        }

        uint32_t pixel_index = (uint32_t)jobWS.sourceclip_x;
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

        for (uint32_t col = 0; col < spriteInfo.width(); ++col) {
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

            err = output_hexbyte((uint8_t)(pixel & 0xFFu), psWS);
            if (err) {
                return err;
            }
            err = output_hexbyte((uint8_t)((pixel >> 8) & 0xFFu), psWS);
            if (err) {
                return err;
            }
            err = output_hexbyte((uint8_t)((pixel >> 16) & 0xFFu), psWS);
            if (err) {
                return err;
            }

            line_bytes += 3;
            if (line_bytes >= 96) {
                err = output_character('\n', psWS);
                if (err) {
                    return err;
                }
                line_bytes = 0;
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
        }

        image -= image_row_bytes;
        if (mask) {
            mask -= mask_row_bytes;
        }
    }

    if (line_bytes != 0) {
        err = output_character('\n', psWS);
        if (err) {
            return err;
        }
    }

    return sprite_inline_end(psWS);
}

static uint32_t sprite_lookup_rgb(const JobWS *job_ws,
                                  PDriverWS& psWS,
                                  uint32_t pixval,
                                  const ColourTrans::Block* table,
                                  const Sprite::Palette& palette)
{
    // FIXME: Share with (at least PS)
    if (table == nullptr)
        return pixval_lookup(pixval, *job_ws);

    // palette only has a size if a palette was requested on entry to the
    // PDriver, and passes validity checks. Use it in preference.
    if (palette.size() > 0)
        return palette[pixval].on;

#if Medusa
    // Is it our truecolour translation table?
    if (table == psWS.m_colourTransAnchor) {
        // If so, the translation has already been done when we
        // plotted the chunk into the temporary sprite, so just
        // expand this grey level to RGB
        uint32_t grey = pixval & 0xFFu;
        return grey | (grey << 8) | (grey << 16);
    }
#endif

    // FIXME: PS casts to uint32_t? Which is correct?
    uint32_t value = ((const uint8_t *)table)[pixval >> 2];
    if ((job_ws->info.features & PDriverInfo::Colour_Colour) != 0)
        return job_ws->getPixelValuesTable()[value];

    return value | (value << 8) | (value << 16);
}

static _kernel_oserror *sprite_output_paletted_inline(const Sprite::ResolvedSelector& sprite,
                                                      const Sprite::Info& spriteInfo,
                                                      bool useMask,
                                                      const ColourTrans::Block* table,
                                                      const Sprite::Palette& palette,
                                                      CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;

    _kernel_oserror *err;

    const Sprite::HeaderView hdr = sprite.header();
    const uint8_t* image = hdr.imagePtr();
    const uint8_t* mask = nullptr;
    if (useMask)
        mask = hdr.maskPtr();

    uint32_t image_row_bytes = hdr.rowBytes();

    uint32_t log2bpp;
    if ((err = OS::xreadModeVariable(hdr.mode(),
                                     OS::ModeVar_Log2BPP,
                                     log2bpp)) != nullptr)
        return err;

    if (log2bpp > 3u)
        return nullptr;

    uint32_t bits_per_pixel = 1u << log2bpp;
    uint32_t pixel_mask = (1u << bits_per_pixel) - 1u;

    uint32_t mask_row_bytes = 0;
    if (mask)
        mask_row_bytes = ((spriteInfo.width() + 31u) >> 5) * 4u;

    uint32_t row_index = hdr.height() - 1 - (uint32_t)ps_job_ws->sourceclip_y;
    image += row_index * image_row_bytes;
    if (mask) {
        mask += row_index * mask_row_bytes;
    }

    if ((err = sprite_inline_begin(spriteInfo.width(), spriteInfo.height(), psWS)) != nullptr)
        return err;

    int line_bytes = 0;

    for (uint32_t row = 0; row < spriteInfo.height(); ++row) {
        err = sprite_check_escape();
        if (err) {
            return err;
        }

        uint32_t pixel_index = (uint32_t)ps_job_ws->sourceclip_x;
        uint32_t bit_index = pixel_index * bits_per_pixel;
        const uint8_t *row_ptr = image;
        const uint32_t *data_word_ptr = (const uint32_t *)(row_ptr + ((bit_index >> 5) << 2));
        uint32_t data_word = *data_word_ptr++;
        if ((bit_index & 31u) != 0u) {
            data_word = sprite_ror(data_word, bit_index & 31u);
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

        for (uint32_t col = 0; col < spriteInfo.width(); ++col) {
            uint32_t pixval = data_word & pixel_mask;
            data_word = sprite_ror(data_word, bits_per_pixel);
            bit_index += bits_per_pixel;
            if ((bit_index & 31u) == 0u) {
                data_word = *data_word_ptr++;
            }

            uint32_t pixel;
            if (mask) {
                if ((mask_word & 1u) == 0u) {
                    pixel = sprite_fake_mask_colour;
                } else {
                    pixel = sprite_lookup_rgb(ps_job_ws, psWS,
                                              pixval, table, palette);
                }
                mask_word >>= 1;
                if ((pixel_index & 31u) == 31u) {
                    mask_word = *(const uint32_t *)mask_ptr;
                    mask_ptr += 4;
                }
            } else {
                pixel = sprite_lookup_rgb(ps_job_ws, psWS,
                                          pixval, table, palette);
            }

            if ((err = output_hexbyte((uint8_t)(pixel & 0xFFu), psWS)) != nullptr)
                return err;
            if ((err = output_hexbyte((uint8_t)((pixel >> 8) & 0xFFu), psWS)) != nullptr)
                return err;
            if ((err = output_hexbyte((uint8_t)((pixel >> 16) & 0xFFu), psWS)) != nullptr)
                return err;

            line_bytes += 3;
            if (line_bytes >= 96) {
                err = output_character('\n', psWS);
                if (err) {
                    return err;
                }
                line_bytes = 0;
            }

            pixel_index++;
        }

        image -= image_row_bytes;
        if (mask) {
            mask -= mask_row_bytes;
        }
    }

    if (line_bytes != 0) {
        err = output_character('\n', psWS);
        if (err) {
            return err;
        }
    }

    return sprite_inline_end(psWS);
}

_kernel_oserror *sprite_mask_commonoutput(const Sprite::Selector& spriteIn,
                                          const Sprite::Info& spriteInfo,
                                          const Size& clip,
                                          CoreWS& ws)
{
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;

    if (!spriteInfo.hasMask())
        return output_immstring("0 0 1 1 re\nf\n", psWS);

    _kernel_oserror *err;
    Sprite::ResolvedSelector sprite;
    if ((err = spriteIn.resolve(sprite)) != nullptr)
        return err;
    
    const Sprite::HeaderView hdr = sprite.header();
    const uint8_t* mask = hdr.maskPtr();
    if (mask == nullptr)
        return output_immstring("0 0 1 1 re\nf\n", psWS);

    // Calulate mask's width from the sprite's pixel width.
    uint32_t mask_row_bytes = ((spriteInfo.width() + 31u) >> 5) * 4u;

    uint32_t row_index = hdr.height() - 1 - (uint32_t)ps_job_ws->sourceclip_y;
    mask += row_index * mask_row_bytes;

    if ((err = sprite_inline_mask_begin(spriteInfo.width(), spriteInfo.height(), psWS)) != nullptr)
        return err;

    int line_bytes = 0;
    for (uint32_t row = 0; row < spriteInfo.height(); ++row) {
        err = sprite_check_escape();
        if (err) {
            return err;
        }

        uint32_t pixel_index = (uint32_t)ps_job_ws->sourceclip_x;
        uint32_t word_index = pixel_index >> 5;
        const uint8_t *mask_ptr = mask + (word_index << 2);
        uint32_t mask_word = *(const uint32_t *)mask_ptr;
        mask_ptr += 4;
        mask_word >>= (pixel_index & 31u);

        uint8_t out_byte = 0;
        uint32_t out_bits = 0;

        for (uint32_t col = 0; col < spriteInfo.width(); ++col) {
            if ((mask_word & 1u) != 0u) {
                out_byte |= (uint8_t)(0x80u >> out_bits);
            }
            out_bits++;
            if (out_bits == 8u) {
                err = output_hexbyte(out_byte, psWS);
                if (err) {
                    return err;
                }
                line_bytes++;
                if (line_bytes >= 48) {
                    err = output_character('\n', psWS);
                    if (err) {
                        return err;
                    }
                    line_bytes = 0;
                }
                out_bits = 0;
                out_byte = 0;
            }

            mask_word >>= 1;
            pixel_index++;
            if ((pixel_index & 31u) == 0u) {
                mask_word = *(const uint32_t *)mask_ptr;
                mask_ptr += 4;
            }
        }

        if (out_bits != 0u) {
            err = output_hexbyte(out_byte, psWS);
            if (err) {
                return err;
            }
            line_bytes++;
            if (line_bytes >= 48) {
                err = output_character('\n', psWS);
                if (err) {
                    return err;
                }
                line_bytes = 0;
            }
        }

        mask -= mask_row_bytes;
    }

    if (line_bytes != 0) {
        if ((err = output_character('\n', psWS)) != nullptr)
            return err;
    }

    return sprite_inline_end(psWS);
}


_kernel_oserror *sprite_commonoutput(const Sprite::Selector& spriteIn,
                                     const Sprite::Info& spriteInfo,
                                     const Size& clip,
                                     const ColourTrans::Block* table,
                                     const Sprite::Palette& palette,
                                     bool useMask,
                                     uint32_t log2bpc,
                                     CoreWS& ws)
{
    (void)log2bpc;

    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;

    _kernel_oserror* err;
    uint32_t log2bpp;
    if ((err = OS::xreadModeVariable(spriteInfo.mode(), OS::ModeVar_Log2BPP, log2bpp)) != nullptr)
        return err;

    Sprite::ResolvedSelector sprite;
    if ((err = spriteIn.resolve(sprite)) != nullptr)
        return err;

    if (log2bpp == 5u) {
        return sprite_output32bpp_inline(sprite, spriteInfo,
                                         useMask, *ps_job_ws, psWS);
    }
    if (log2bpp == 4u) {
        return sprite_output16bpp_inline(sprite, spriteInfo,
                                         useMask, *ps_job_ws, psWS);
    }

    return sprite_output_paletted_inline(sprite, spriteInfo,
                                         useMask, table, palette, ws);
}

_kernel_oserror *sprite_put(const Sprite::Selector& sprite,
                            OSUnitCoords coords,
                            Sprite::TransformAction gcolAction,
                            const int32_t *scale,
                            const ColourTrans::Block* table,
                            CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err;
    bool useMask = !!(gcolAction & Sprite::PlotAction_UseMask);
    const int32_t *scale_factors = nullptr;
    Sprite::Palette palette;
    Sprite::Info spriteInfo;

    if (table == (ColourTrans::Block*)-1)
        table = nullptr;

#if Medusa
    ColourTransBlock32K colourTrans32K(psWS.m_colourTransAnchor);
#endif

    ps_job_ws->sourceclip_x = 0;
    ps_job_ws->sourceclip_y = 0;

    uint8_t old_passthrough = ws.passthrough;
    psWS.globaltempws.spritePlotting.sprpassthrough = old_passthrough;
    ws.passthrough = (uint8_t)(old_passthrough | Passthrough_Sprite);

#if PSCoordSpeedUps
    if ((err = ensure_OScoords(*ps_job_ws, psWS)) != nullptr)
        goto sprite_put_cleanup;
#endif

    if ((err = output_gsave(*ps_job_ws, psWS)) != nullptr)
        goto sprite_put_cleanup;

    if ((err = sprite_translateby(coords.x, coords.y, psWS)) != nullptr)
        goto sprite_put_cleanup;

    scale_factors = scale;

    // Check whether the user has asked to use the sprite's palette, rather
    // than the translation table.  Adjust if so.
    // https://www.riscosopen.org/wiki/documentation/show/OS_SpriteOp%20Scaled%2FTransformed%20Plot%20Flags
    if ((err = sprite_checkR5bit4(sprite, gcolAction, palette)) != nullptr)
        goto sprite_put_cleanup;

    if ((err = spriteInfo.get(sprite)) != nullptr)
        goto sprite_put_cleanup;

    if (spriteInfo.width() == 0 || spriteInfo.height() == 0) {
        err = output_grestore(*ps_job_ws, psWS);
        goto sprite_put_cleanup;
    }

    if (!spriteInfo.hasMask())
        useMask = false;

    if ((gcolAction & Sprite::PlotAction_GCOLMask) != OS::GCOLAction_Source) {
        err = output_grestore(*ps_job_ws, psWS);
        goto sprite_put_cleanup;
    }

#if Medusa
    uint32_t log2bpp;
    if ((err = OS::xreadModeVariable(spriteInfo.mode(), OS::ModeVar_Log2BPP, log2bpp)) != nullptr)
        goto sprite_put_cleanup;

    if (log2bpp == 4 || log2bpp == 5) {
        // If output is destined for a monochrome printer, fudge the sprite mode.
        if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) == 0) {
            Sprite::ModeWord modeWord(spriteInfo.mode());
    
            if ((err = colourTrans32K.makeColourTable(modeWord)) != nullptr)
                goto sprite_put_cleanup;

            table = &colourTrans32K;
    
            // Given the sprite is 16bpp or 32bpp, the spriteMode must be a 
            // RO3.5 or RO5 format ModeWord.
    
            // Massage the sprite mode word into a new RO3.5 ModeWord that
            // has a similar DPI, but which is 8bpp for greyscaling purposes.
            Sprite::ModeWord greyMode = medusa_same_dpi_g256_mode(modeWord);

            spriteInfo.setMode(greyMode);
        }
    }
#endif

    {
        int32_t scale_x = 1;
        int32_t scale_y = 1;
        int32_t scale_x_div = 1;
        int32_t scale_y_div = 1;
        if (scale_factors != nullptr && scale_factors != (const int32_t *)-1) {
            scale_x = scale_factors[0];
            scale_y = scale_factors[1];
            scale_x_div = scale_factors[2];
            scale_y_div = scale_factors[3];
        }

        int64_t pixel_scale_x = (int64_t)scale_x * (1 << core_job_ws->screenVars.currxeig);
        int64_t pixel_scale_y = (int64_t)scale_y * (1 << core_job_ws->screenVars.curryeig);
        pixel_scale_x = scale_x_div ? (pixel_scale_x / scale_x_div) : pixel_scale_x;
        pixel_scale_y = scale_y_div ? (pixel_scale_y / scale_y_div) : pixel_scale_y;

        int64_t draw_w = (int64_t)spriteInfo.width() * pixel_scale_x;
        int64_t draw_h = (int64_t)spriteInfo.height() * pixel_scale_y;

        if ((err = output_numberspace((int32_t)draw_w, psWS)) != nullptr)
            goto sprite_put_cleanup;
        if ((err = output_numberspace(0, psWS)) != nullptr)
            goto sprite_put_cleanup;
        if ((err = output_numberspace(0, psWS)) != nullptr)
            goto sprite_put_cleanup;
        if ((err = output_numberspace((int32_t)draw_h, psWS)) != nullptr)
            goto sprite_put_cleanup;
        if ((err = output_numberspace(0, psWS)) != nullptr)
            goto sprite_put_cleanup;
        if ((err = output_numberspace(0, psWS)) != nullptr)
            goto sprite_put_cleanup;
        if ((err = output_immstring("cm\n", psWS)) != nullptr)
            goto sprite_put_cleanup;
    }

    if ((err = sprite_commonoutput(sprite, spriteInfo, spriteInfo.size(),
                                   table, palette, useMask, 0,
                                   ws)) != nullptr)
    {
        goto sprite_put_cleanup;
    }

    err = output_grestore(*ps_job_ws, psWS);

sprite_put_cleanup:
#if Medusa
    // colourTrans32K should be auto-destroyed.
#endif
    ws.passthrough = old_passthrough;

    return err;
}

_kernel_oserror *sprite_mask(const Sprite::Selector& sprite,
                            int32_t x,
                            int32_t y,
                            Sprite::TransformAction gcolAction,
                            const int32_t *scale,
                            const void *trans_table,
                            CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    (void)gcolAction;
    (void)trans_table;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = nullptr;

    Sprite::Info spriteInfo;

    ps_job_ws->sourceclip_x = 0;
    ps_job_ws->sourceclip_y = 0;

    uint8_t old_passthrough = ws.passthrough;
    psWS.globaltempws.spritePlotting.sprpassthrough = old_passthrough;
    ws.passthrough = (uint8_t)(old_passthrough | Passthrough_Sprite);

#if PSCoordSpeedUps
    err = ensure_OScoords(*ps_job_ws, psWS);
    if (err) {
        goto sprite_mask_cleanup;
    }
    err = colour_ensure(ws);
    if (err) {
        goto sprite_mask_cleanup;
    }
#endif
    err = output_gsave(*ps_job_ws, psWS);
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
        err = output_grestore(*ps_job_ws, psWS);
        goto sprite_mask_cleanup;
    }

    (void)scale;
    {
        int32_t scale_x = 1;
        int32_t scale_y = 1;
        int32_t scale_x_div = 1;
        int32_t scale_y_div = 1;
        if (scale != nullptr && scale != (const int32_t *)-1) {
            scale_x = scale[0];
            scale_y = scale[1];
            scale_x_div = scale[2];
            scale_y_div = scale[3];
        }

        int64_t pixel_scale_x = (int64_t)scale_x * (1 << core_job_ws->screenVars.currxeig);
        int64_t pixel_scale_y = (int64_t)scale_y * (1 << core_job_ws->screenVars.curryeig);
        pixel_scale_x = scale_x_div ? (pixel_scale_x / scale_x_div) : pixel_scale_x;
        pixel_scale_y = scale_y_div ? (pixel_scale_y / scale_y_div) : pixel_scale_y;

        int64_t draw_w = (int64_t)spriteInfo.width() * pixel_scale_x;
        int64_t draw_h = (int64_t)spriteInfo.height() * pixel_scale_y;

        if ((err = output_numberspace((int32_t)draw_w, psWS)) != nullptr)
            goto sprite_mask_cleanup;
        if ((err = output_numberspace(0, psWS)) != nullptr)
            goto sprite_mask_cleanup;
        if ((err = output_numberspace(0, psWS)) != nullptr)
            goto sprite_mask_cleanup;
        if ((err = output_numberspace((int32_t)draw_h, psWS)) != nullptr)
            goto sprite_mask_cleanup;
        if ((err = output_numberspace(0, psWS)) != nullptr)
            goto sprite_mask_cleanup;
        if ((err = output_numberspace(0, psWS)) != nullptr)
            goto sprite_mask_cleanup;
        if ((err = output_immstring("cm\n", psWS)) != nullptr)
            goto sprite_mask_cleanup;
    }

    err = sprite_mask_commonoutput(sprite, spriteInfo, spriteInfo.size(), ws);
    if (err) {
        goto sprite_mask_cleanup;
    }

    err = output_grestore(*ps_job_ws, psWS);

sprite_mask_cleanup:
    ws.passthrough = old_passthrough;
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
    OSUnitCoords coords;
    coords.x = (uint32_t)x;
    coords.y = (uint32_t)y;
    return sprite_put(sprite, coords, Sprite::TransformAction(gcolAction),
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
    return sprite_mask(sprite, x, y, Sprite::TransformAction(gcolAction),
                       scale, table, ws);
}
