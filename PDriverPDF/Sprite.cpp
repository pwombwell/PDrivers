#include "PDriverPDF/Sprite.h"

#include <stddef.h>

#include "Core/ColTrans.h"
#include "Core/Constants.h"
#include "Core/Sprite.h"
#include "Core/OS.h"
#include "PDriverPDF/Colour.h"
#include "PDriverPDF/GlobalWS.h"
#include "PDriverPDF/JobWS.h"
#include "PDriverPDF/PDriverPDF.h"
#include "PDriverPDF/Private.h"

extern const uint32_t ModHandReason_Claim;
extern const uint32_t ModHandReason_Free;

#if Medusa
extern const uint32_t SpriteType_New16bpp;
extern const uint32_t SpriteType_New32bpp;
#endif
/* Helpers from Core/Colour. */
extern uint32_t pixval_lookup(const CoreJobWorkspace *core_job_ws, uint32_t pixval);

/* External helpers. */
_kernel_oserror *pdriver_escape_error(void);
#if Medusa
uint32_t medusa_same_dpi_g256_mode(uint32_t mode_word);
#endif

static const uint32_t sprite_table_tag_32k = (uint32_t)('3' | ('2' << 8) | ('K' << 16) | ('.' << 24));
static const uint32_t sprite_table_tag_32kplus = (uint32_t)('3' | ('2' << 8) | ('K' << 16) | ('+' << 24));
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
    return NULL;
}

static _kernel_oserror *sprite_inline_begin(int32_t width,
                                           int32_t height,
                                        PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_immstring("BI\n/W ", ps_ws);
    if (err) {
        return err;
    }
    err = output_number(width, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring(" /H ", ps_ws);
    if (err) {
        return err;
    }
    err = output_number(height, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring(" /CS /RGB /BPC 8 /F /AHx\nID\n", ps_ws);
}

static _kernel_oserror *sprite_inline_end(PDriverPDFGlobalWorkspace *ps_ws) {
    return output_immstring(">\nEI\n", ps_ws);
}

static _kernel_oserror *sprite_inline_mask_begin(int32_t width,
                                                int32_t height,
                                            PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_immstring("BI\n/W ", ps_ws);
    if (err) {
        return err;
    }
    err = output_number(width, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring(" /H ", ps_ws);
    if (err) {
        return err;
    }
    err = output_number(height, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring(" /BPC 1 /IM true /F /AHx\nID\n", ps_ws);
}

static uint32_t sprite_ror(uint32_t value, uint32_t shift) {
    shift &= 31u;
    if (shift == 0u) {
        return value;
    }
    return (value >> shift) | (value << (32u - shift));
}

static _kernel_oserror* sprite_checkR5bit4(uint32_t reason,
                               const void *sprite_area,
                               const void *sprite_name_or_ptr,
                               uint32_t gcol_action,
                               const void **trans_table_io)
{
    if ((gcol_action & (1u << 4)) == 0u)
        return nullptr;

    uint32_t r[8];
    r[0] = (reason & ~0xFFu) | SpriteReason_CreateRemovePalette;
    r[1] = (uint32_t)(uintptr_t)sprite_area;
    r[2] = (uint32_t)(uintptr_t)sprite_name_or_ptr;
    r[3] = -1;

    // Read palette size into R3, sprite mode to R5
    _kernel_oserror *err = XOS_SpriteOpB8(r, r);
    if (err)
        return err;

    uint32_t paletteSize = r[3];
    uint32_t palettePtr = r[4];
    uint32_t mode = r[5];

    uint32_t log2bpp;
    if ((err = XOS_ReadModeVariable(mode, VduExt_Log2BPP, log2bpp)) != nullptr)
        return err;

    if (paletteSize == 0u || log2bpp == 4u || log2bpp == 5u)
        return nullptr;

    uint32_t bits_per_pixel = 1u << log2bpp;
    uint32_t colours = 1u << bits_per_pixel;
    if (paletteSize == colours) {
#if PSAllowHighTables
        palettePtr |= 1u << 0;
#else
        palettePtr |= 1u << 31;
#endif
        *trans_table_io = (const void *)palettePtr;
    }

    return nullptr;
}

static _kernel_oserror *sprite_translateby(int32_t dx,
                                          int32_t dy,
                                        PDriverPDFGlobalWorkspace *ps_ws) {
    if ((dx | dy) == 0) {
        return NULL;
    }
    _kernel_oserror *err = output_numberspace(1, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(0, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(0, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(1, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(dx, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(dy, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("cm\n", ps_ws);
}

#if Medusa
void sprite_clear32Ktable(PDriverPDFGlobalWorkspace *ps_ws) {
    ps_ws->colourtrans32K[1] = 0;
}

_kernel_oserror *sprite_free32Ktable(PDriverPDFGlobalWorkspace *ps_ws) {
    uint32_t table = ps_ws->colourtrans32K[1];
    if (table == 0u) {
        return NULL;
    }

    uint32_t base = table;
    if (ps_ws->colourtrans32K[0] != sprite_table_tag_32k) {
        base -= CTrans32Kplus_ExpectedSize;
    }

    ps_ws->colourtrans32K[1] = 0;
        return XOS_Module(ModHandReason_Free, (void *)(uintptr_t)base, 0, NULL);
}

static uint32_t sprite_map444(uint32_t value, int rgb) {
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

static uint32_t sprite_map555(uint32_t value, int rgb) {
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

static uint32_t sprite_map565(uint32_t value, int rgb) {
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

_kernel_oserror *sprite_make32Ktable(uint32_t sprite_mode,
                                    const void **table_out,
                                PDriverPDFGlobalWorkspace *ps_ws)
{
    uint32_t sprite_type = sprite_mode >> 27;
    uint32_t header_size = 0;
    if (sprite_type != SpriteType_New16bpp && sprite_type != SpriteType_New32bpp) {
        header_size = CTrans32Kplus_ExpectedSize;
    }

    _kernel_oserror *err;
    uint32_t ncolour;
    if ((err = XOS_ReadModeVariable(sprite_mode,
                                    VduExt_NColour,
                                    ncolour)) != nullptr)
        return err;

    uint32_t mode_flags;
    if ((err = XOS_ReadModeVariable(sprite_mode,
                                    VduExt_ModeFlags,
                                    mode_flags)) != nullptr)
        return err;

    uint32_t log2bpp;
    if ((err = XOS_ReadModeVariable(sprite_mode,
                                    VduExt_Log2BPP,
                                    log2bpp)) != nullptr)
        return err;

    ncolour++; // NColour is 1 less
    if (ncolour == 0u) {
        ncolour = 32u * 1024u;
        header_size = 0;
        mode_flags &= ~ModeFlag_DataFormatSub_RGB;
    }

    if (ncolour == 64u * 1024u && (mode_flags & ModeFlag_64k) != 0u) {
        ncolour = 32u * 1024u;
    }

    int rgb = (mode_flags & ModeFlag_DataFormatSub_RGB) != 0u;
    uint32_t (*map_fn)(uint32_t, int) = sprite_map565;
    if (ncolour < 32u * 1024u) {
        map_fn = sprite_map444;
    } else if (ncolour == 32u * 1024u) {
        map_fn = sprite_map555;
    }

    uint32_t entries = ncolour;
    uint32_t total_bytes = entries + header_size;
    void *table = NULL;
    err = XOS_Module(ModHandReason_Claim, NULL, total_bytes, &table);
    if (err) {
        return err;
    }

    uint8_t *table_bytes = (uint8_t *)table + header_size;
    for (int32_t value = (int32_t)entries - 1; value >= 0; --value) {
        uint32_t bgr = map_fn((uint32_t)value, rgb);
        uint8_t grey = colour_rgbtogrey(bgr << 8);
        table_bytes[value] = grey;
    }

    ps_ws->colourtrans32K[0] = header_size == 0u ? sprite_table_tag_32k : sprite_table_tag_32kplus;
    ps_ws->colourtrans32K[1] = (uint32_t)(uintptr_t)table_bytes;
    ps_ws->colourtrans32K[2] = ps_ws->colourtrans32K[0];

    if (header_size != 0u) {
        uint8_t *header = (uint8_t *)table;
        *(uint32_t *)(header + CTrans32Kplus_SrcNColour) = ncolour - 1u;
        *(uint32_t *)(header + CTrans32Kplus_SrcModeFlags) = mode_flags;
        *(uint32_t *)(header + CTrans32Kplus_SrcLog2BPP) = log2bpp;
        *(uint32_t *)(header + CTrans32Kplus_DestCount) = 256u;
        *(uint32_t *)(header + CTrans32Kplus_TableFormat) =
            (0u << 0) | (CTrans32Kplus_ExpectedSize << 16);
    }

    if (table_out) {
        *table_out = (const void *)(uintptr_t)&ps_ws->colourtrans32K[0];
    }
    return NULL;
}
#endif

// Take any way to refer to a sprite and convert to a pointer in user area.
static _kernel_oserror *sprite_getspriteaddress(OS_SpriteOp::Flags& flags,
                                                const OS_SpriteOp::Area*& area,
                                                OS_SpriteOp::Id& id)
{
    _kernel_oserror *err;

    // Is it "system sprite pool" (dyn area 3)
    if ((flags & (256 + 512)) == 0u) {
        void *sys_area;
        if ((err = XOS_ReadDynamicArea(3, &sys_area)) != nullptr)
            return err;
        
        area = sys_area;
        flags = OS_SpriteOp::Flags(flags | OS_SpriteOp::Flags_UserArea);
    }

    OS_SpriteOp::Header* header;
    if ((err = OS_SpriteOp::xselectSprite(flags, area, id,
                                          header)) != nullptr)
        return err;

    id = header;;

    return nullptr;
}

static _kernel_oserror *sprite_output32bpp_inline(OS_SpriteOp::Flags flags,
                                                  const OS_SpriteOp::Area* area,
                                                  OS_SpriteOp::Id id,
                                                 uint32_t width_pixels,
                                                 uint32_t height_pixels,
                                                 OS_SpriteOp::Action mask_flag,
                                                 PDriverPDFJobWorkspace *ps_job_ws,
                                                 PDriverPDFGlobalWorkspace *ps_ws)
{
    _kernel_oserror *err;
    
    if ((err = sprite_getspriteaddress(flags, area, id)) != nullptr)
        return err;

    const OS_SpriteOp::Header* hdr = id.toHeader();
    const uint8_t *image = ((const uint8_t *)hdr) + hdr->image;
    const uint8_t *mask = nullptr;

    if (mask_flag == OS_SpriteOp_UseMask) {
        mask = ((const uint8_t *)hdr) + hdr->mask;
        if (mask == image)
            mask = nullptr;
    }

    uint32_t image_row_bytes = (hdr->width + 1u) * 4u;

    uint32_t mode_flags;
    if ((err = XOS_ReadModeVariable(hdr->mode,
                                    VduExt_ModeFlags,
                                    mode_flags)) != nullptr)
        return err;
   
    mode_flags &= ModeFlag_DataFormatFamily_Mask | ModeFlag_DataFormatSub_RGB;

    uint32_t mask_row_bytes = 0;
    if (mask) {
        bool hasMask;
        int width, height;
        OS::Mode mode;
        if ((err = OS_SpriteOp::xreadSpriteInfo(reason, area, sprite_ptr,
                                                width, height, hasMask, mode)))
            return err;
        
        mask_row_bytes = ((width + 31u) >> 5) * 4u;
    }

    uint32_t row_index = hdr->height - (uint32_t)ps_job_ws->sourceclip_y;
    image += row_index * image_row_bytes;
    if (mask) {
        mask += row_index * mask_row_bytes;
    }

    err = sprite_inline_begin((int32_t)width_pixels, (int32_t)height_pixels, ps_ws);
    if (err) {
        return err;
    }

    int line_bytes = 0;

    for (uint32_t row = 0; row < height_pixels; ++row) {
        err = sprite_check_escape();
        if (err) {
            return err;
        }

        uint32_t pixel_index = (uint32_t)ps_job_ws->sourceclip_x;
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

        for (uint32_t col = 0; col < width_pixels; ++col) {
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

            if (do_swizzle && (mode_flags & ModeFlag_DataFormatSub_RGB) != 0u) {
                uint32_t lr = pixel << 8;
                pixel &= 0x0000FF00u;
                pixel |= sprite_ror(lr, 24u);
            }

            err = output_hexbyte((uint8_t)(pixel & 0xFFu), ps_ws);
            if (err) {
                return err;
            }
            err = output_hexbyte((uint8_t)((pixel >> 8) & 0xFFu), ps_ws);
            if (err) {
                return err;
            }
            err = output_hexbyte((uint8_t)((pixel >> 16) & 0xFFu), ps_ws);
            if (err) {
                return err;
            }

            line_bytes += 3;
            if (line_bytes >= 96) {
                err = output_character('\n', ps_ws);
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
        err = output_character('\n', ps_ws);
        if (err) {
            return err;
        }
    }

    return sprite_inline_end(ps_ws);
}

static _kernel_oserror *sprite_output16bpp_inline(uint32_t reason,
                                                 const void *sprite_area,
                                                 const void *sprite_name_or_ptr,
                                                 uint32_t width_pixels,
                                                 uint32_t height_pixels,
                                                 uint32_t mask_flag,
                                                 PDriverPDFJobWorkspace *ps_job_ws,
                                                 PDriverPDFGlobalWorkspace *ps_ws) {
    const void *area = sprite_area;
    const void *sprite_ptr = sprite_name_or_ptr;
    _kernel_oserror *err = sprite_getspriteaddress(&reason, &area, &sprite_ptr);
    if (err) {
        return err;
    }

    const SpriteHeader *hdr = (const SpriteHeader *)sprite_ptr;
    const uint8_t *image = ((const uint8_t *)hdr) + hdr->image_offset;
    const uint8_t *mask = NULL;
    if (mask_flag == 8u) {
        mask = ((const uint8_t *)hdr) + hdr->mask_offset;
        if (mask == image) {
            mask = NULL;
        }
    }

    uint32_t image_row_bytes = (hdr->width + 1u) * 4u;

    uint32_t mode_flags;
    if ((err = XOS_ReadModeVariable(hdr->mode, VduExt_ModeFlags, mode_flags)) != nullptr)
        return err;

    uint32_t ncolour;
    if ((err = XOS_ReadModeVariable(hdr->mode, VduExt_NColour, ncolour)) != nullptr)
        return err;

    ncolour++;
    if (ncolour == 65536u && (mode_flags & ModeFlag_FullPalette) != 0u) {
        ncolour >>= 1;
    }

    uint32_t (*map_fn)(uint32_t, int) = sprite_map565;
    if (ncolour < 32768u) {
        map_fn = sprite_map444;
    } else if (ncolour == 32768u) {
        map_fn = sprite_map555;
    }
    int rgb = (mode_flags & ModeFlag_DataFormatSub_RGB) != 0u;

    uint32_t mask_row_bytes = 0;
    if (mask) {
        uint32_t r[4];
        r[0] = (reason & ~0xFFu) | SpriteReason_ReadSpriteSize;
        r[1] = (uint32_t)(uintptr_t)area;
        r[2] = (uint32_t)(uintptr_t)sprite_ptr;
        if ((err = XOS_SpriteOpB4(r, r)) != nullptr)
            return err;

        mask_row_bytes = ((r[3] + 31u) >> 5) * 4u;
    }

    uint32_t row_index = hdr->height - (uint32_t)ps_job_ws->sourceclip_y;
    image += row_index * image_row_bytes;
    if (mask) {
        mask += row_index * mask_row_bytes;
    }

    err = sprite_inline_begin((int32_t)width_pixels, (int32_t)height_pixels, ps_ws);
    if (err) {
        return err;
    }

    int line_bytes = 0;

    for (uint32_t row = 0; row < height_pixels; ++row) {
        err = sprite_check_escape();
        if (err) {
            return err;
        }

        uint32_t pixel_index = (uint32_t)ps_job_ws->sourceclip_x;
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

        for (uint32_t col = 0; col < width_pixels; ++col) {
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

            err = output_hexbyte((uint8_t)(pixel & 0xFFu), ps_ws);
            if (err) {
                return err;
            }
            err = output_hexbyte((uint8_t)((pixel >> 8) & 0xFFu), ps_ws);
            if (err) {
                return err;
            }
            err = output_hexbyte((uint8_t)((pixel >> 16) & 0xFFu), ps_ws);
            if (err) {
                return err;
            }

            line_bytes += 3;
            if (line_bytes >= 96) {
                err = output_character('\n', ps_ws);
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
        err = output_character('\n', ps_ws);
        if (err) {
            return err;
        }
    }

    return sprite_inline_end(ps_ws);
}

static uint32_t sprite_lookup_rgb(const CoreJobWorkspace *core_job_ws,
                                  const PDriverPDFJobWorkspace *ps_job_ws,
                                  const PDriverPDFGlobalWorkspace *ps_ws,
                                  uint32_t pixval,
                                  const void *trans_table) {
    if (trans_table == NULL) {
        return pixval_lookup(core_job_ws, pixval);
    }

    uintptr_t table = (uintptr_t)trans_table;
#if PSAllowHighTables
    if ((table & (1u << 0)) != 0u) {
        table &= ~(uintptr_t)(1u << 0);
        return ((const uint32_t *)table)[pixval * 2u];
    }
#else
    if ((table & (1u << 31)) != 0u) {
        table &= ~(uintptr_t)(1u << 31);
        return ((const uint32_t *)table)[pixval * 2u];
    }
#endif

#if Medusa
    if (table == (uintptr_t)&ps_ws->colourtrans32K[0]) {
        uint32_t grey = pixval & 0xFFu;
        return grey | (grey << 8) | (grey << 16);
    }
#endif

    uint8_t value = ((const uint8_t *)table)[pixval];
    if ((core_job_ws->info_features & 1u) != 0u) {
        return ps_job_ws->pixelvalues[value];
    }
    return value | (value << 8) | (value << 16);
}

static _kernel_oserror *sprite_output_paletted_inline(uint32_t reason,
                                                     const void *sprite_area,
                                                     const void *sprite_name_or_ptr,
                                                     uint32_t width_pixels,
                                                     uint32_t height_pixels,
                                                     uint32_t mask_flag,
                                                     const void *trans_table,
                                                     CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;

    const void *area = sprite_area;
    const void *sprite_ptr = sprite_name_or_ptr;
    _kernel_oserror *err = sprite_getspriteaddress(&reason, &area, &sprite_ptr);
    if (err) {
        return err;
    }

    const SpriteHeader *hdr = (const SpriteHeader *)sprite_ptr;
    const uint8_t *image = ((const uint8_t *)hdr) + hdr->image_offset;
    const uint8_t *mask = NULL;
    if (mask_flag == 8u) {
        mask = ((const uint8_t *)hdr) + hdr->mask_offset;
        if (mask == image) {
            mask = NULL;
        }
    }

    uint32_t image_row_bytes = (hdr->width + 1u) * 4u;

    uint32_t log2bpp;
    if ((err = XOS_ReadModeVariable(hdr->mode,
                                    VduExt_Log2BPP,
                                    log2bpp)) != nullptr)
        return err;

    if (log2bpp > 3u)
        return nullptr;

    uint32_t bits_per_pixel = 1u << log2bpp;
    uint32_t pixel_mask = (1u << bits_per_pixel) - 1u;

    uint32_t mask_row_bytes = 0;
    if (mask) {
        uint32_t r[4];
        r[0] = (reason & ~0xFFu) | SpriteReason_ReadSpriteSize;
        r[1] = (uint32_t)(uintptr_t)area;
        r[2] = (uint32_t)(uintptr_t)sprite_ptr;
        if ((err = XOS_SpriteOpB4(r, r)) != nullptr)
            return err;

        mask_row_bytes = ((r[3] + 31u) >> 5) * 4u;
    }

    uint32_t row_index = hdr->height - (uint32_t)ps_job_ws->sourceclip_y;
    image += row_index * image_row_bytes;
    if (mask) {
        mask += row_index * mask_row_bytes;
    }

    err = sprite_inline_begin((int32_t)width_pixels, (int32_t)height_pixels, ps_ws);
    if (err) {
        return err;
    }

    int line_bytes = 0;

    for (uint32_t row = 0; row < height_pixels; ++row) {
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

        for (uint32_t col = 0; col < width_pixels; ++col) {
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
                    pixel = sprite_lookup_rgb(core_job_ws, ps_job_ws, ps_ws,
                                              pixval, trans_table);
                }
                mask_word >>= 1;
                if ((pixel_index & 31u) == 31u) {
                    mask_word = *(const uint32_t *)mask_ptr;
                    mask_ptr += 4;
                }
            } else {
                pixel = sprite_lookup_rgb(core_job_ws, ps_job_ws, ps_ws,
                                          pixval, trans_table);
            }

            err = output_hexbyte((uint8_t)(pixel & 0xFFu), ps_ws);
            if (err) {
                return err;
            }
            err = output_hexbyte((uint8_t)((pixel >> 8) & 0xFFu), ps_ws);
            if (err) {
                return err;
            }
            err = output_hexbyte((uint8_t)((pixel >> 16) & 0xFFu), ps_ws);
            if (err) {
                return err;
            }

            line_bytes += 3;
            if (line_bytes >= 96) {
                err = output_character('\n', ps_ws);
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
        err = output_character('\n', ps_ws);
        if (err) {
            return err;
        }
    }

    return sprite_inline_end(ps_ws);
}

static _kernel_oserror *sprite_output_mask_inline(uint32_t reason,
                                                 const void *sprite_area,
                                                 const void *sprite_name_or_ptr,
                                                 uint32_t width_pixels,
                                                 uint32_t height_pixels,
                                                 uint32_t mask_exists,
                                                 PDriverPDFJobWorkspace *ps_job_ws,
                                                 PDriverPDFGlobalWorkspace *ps_ws) {
    if (mask_exists == 0u) {
        return output_immstring("0 0 1 1 re\nf\n", ps_ws);
    }

    const void *area = sprite_area;
    const void *sprite_ptr = sprite_name_or_ptr;
    _kernel_oserror *err = sprite_getspriteaddress(&reason, &area, &sprite_ptr);
    if (err) {
        return err;
    }

    const SpriteHeader *hdr = (const SpriteHeader *)sprite_ptr;
    const uint8_t *image = ((const uint8_t *)hdr) + hdr->image_offset;
    const uint8_t *mask = ((const uint8_t *)hdr) + hdr->mask_offset;
    if (mask == image) {
        return output_immstring("0 0 1 1 re\nf\n", ps_ws);
    }

    uint32_t mask_row_bytes = 0;
    {
        uint32_t r[4];
        r[0] = (reason & ~0xFFu) | SpriteReason_ReadSpriteSize;
        r[1] = (uint32_t)(uintptr_t)area;
        r[2] = (uint32_t)(uintptr_t)sprite_ptr;
        if ((err = XOS_SpriteOpB4(r, r)) != nullptr)
            return err;

        mask_row_bytes = ((r[3] + 31u) >> 5) * 4u;
    }

    uint32_t row_index = hdr->height - (uint32_t)ps_job_ws->sourceclip_y;
    mask += row_index * mask_row_bytes;

    err = sprite_inline_mask_begin((int32_t)width_pixels, (int32_t)height_pixels, ps_ws);
    if (err) {
        return err;
    }

    int line_bytes = 0;
    for (uint32_t row = 0; row < height_pixels; ++row) {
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

        for (uint32_t col = 0; col < width_pixels; ++col) {
            if ((mask_word & 1u) != 0u) {
                out_byte |= (uint8_t)(0x80u >> out_bits);
            }
            out_bits++;
            if (out_bits == 8u) {
                err = output_hexbyte(out_byte, ps_ws);
                if (err) {
                    return err;
                }
                line_bytes++;
                if (line_bytes >= 48) {
                    err = output_character('\n', ps_ws);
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
            err = output_hexbyte(out_byte, ps_ws);
            if (err) {
                return err;
            }
            line_bytes++;
            if (line_bytes >= 48) {
                err = output_character('\n', ps_ws);
                if (err) {
                    return err;
                }
                line_bytes = 0;
            }
        }

        mask -= mask_row_bytes;
    }

    if (line_bytes != 0) {
        err = output_character('\n', ps_ws);
        if (err) {
            return err;
        }
    }

    return sprite_inline_end(ps_ws);
}


_kernel_oserror *sprite_commonoutput(uint32_t reason,
                                    const void *sprite_area,
                                    const void *sprite_name_or_ptr,
                                    int32_t width_pixels,
                                    int32_t height_pixels,
                                    uint32_t sprite_mode,
                                    const void *trans_table,
                                    uint32_t mask_flag,
                                    uint32_t log2bpc,
                                    CoreGlobalWorkspace *core_ws)
{
    (void)sprite_mode;
    (void)log2bpc;

    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;

    _kernel_oserror* err;
    uint32_t log2bpp;
    if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_Log2BPP, log2bpp)) != nullptr)
        return err;


    if (log2bpp >= 4u) {
        if (log2bpp == 5u) {
            return sprite_output32bpp_inline(reason, sprite_area, sprite_name_or_ptr,
                                             (uint32_t)width_pixels, (uint32_t)height_pixels,
                                             mask_flag, ps_job_ws, ps_ws);
        }
        if (log2bpp == 4u) {
            return sprite_output16bpp_inline(reason, sprite_area, sprite_name_or_ptr,
                                             (uint32_t)width_pixels, (uint32_t)height_pixels,
                                             mask_flag, ps_job_ws, ps_ws);
        }
    }

    return sprite_output_paletted_inline(reason, sprite_area, sprite_name_or_ptr,
                                         (uint32_t)width_pixels, (uint32_t)height_pixels,
                                         mask_flag, trans_table, core_ws);
}

_kernel_oserror *sprite_mask_commonoutput(uint32_t reason,
                                         const void *sprite_area,
                                         const void *sprite_name_or_ptr,
                                         int32_t width_pixels,
                                         int32_t height_pixels,
                                         uint32_t sprite_mode,
                                         uint32_t mask_exists,
                                         uint32_t log2bpc,
                                         CoreGlobalWorkspace *core_ws) {
    (void)sprite_mode;
    (void)log2bpc;

    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;

    return sprite_output_mask_inline(reason, sprite_area, sprite_name_or_ptr,
                                     (uint32_t)width_pixels, (uint32_t)height_pixels,
                                     mask_exists, ps_job_ws, ps_ws);
}

_kernel_oserror *sprite_put(uint32_t reason,
                           const void *sprite_area,
                           const void *sprite_name_or_ptr,
                           int32_t x,
                           int32_t y,
                           uint32_t gcol_action,
                           const int32_t *scale,
                           const void *trans_table,
                           CoreGlobalWorkspace *core_ws)
{
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    const void *table = trans_table;
    _kernel_oserror *err;
    uint32_t action = 0;
    const int32_t *scale_factors = NULL;

    uint32_t spriteWidth;
    uint32_t spriteHeight;
    uint32_t spriteMode;
    bool mask;

    if (table == (const void *)-1) {
        table = NULL;
    }

#if Medusa
    sprite_clear32Ktable(ps_ws);
#endif

    ps_job_ws->sourceclip_x = 0;
    ps_job_ws->sourceclip_y = 0;

    uint8_t old_passthrough = core_ws->passthrough;
    ps_ws->globaltempws[sprpassthrough] = old_passthrough;
    core_ws->passthrough = (uint8_t)(old_passthrough | passthrough_spr);

#if PSCoordSpeedUps
    err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        goto sprite_put_cleanup;
    }
#endif
    err = output_gsave(ps_job_ws, ps_ws);
    if (err) {
        goto sprite_put_cleanup;
    }

    err = sprite_translateby(x, y, ps_ws);
    if (err) {
        goto sprite_put_cleanup;
    }

    action = gcol_action & 0xF;
    scale_factors = scale;

    if ((err = sprite_checkR5bit4(reason, sprite_area, sprite_name_or_ptr, gcol_action, &table)) != nullptr)
        goto sprite_put_cleanup;

    uint32_t r[8];
    r[0] = (reason & ~0xFFu) | SpriteReason_ReadSpriteSize;
    r[1] = (uint32_t)(uintptr_t)sprite_area;
    r[2] = (uint32_t)(uintptr_t)sprite_name_or_ptr;
    if ((err = XOS_SpriteOpB8(r, r)) != nullptr)
        goto sprite_put_cleanup;

    spriteWidth = r[3];
    spriteHeight = r[4];
    mask = r[5] == 1;
    spriteMode = r[6];

    if (spriteWidth == 0u || spriteHeight == 0u) {
        err = output_grestore(ps_job_ws, ps_ws);
        goto sprite_put_cleanup;
    }

    if (mask) {
        action &= 7u;
    }
    if ((action & 7u) != 0u) {
        err = output_grestore(ps_job_ws, ps_ws);
        goto sprite_put_cleanup;
    }

#if Medusa
    uint32_t log2bpp;
    if ((err = XOS_ReadModeVariable(spriteMode, VduExt_Log2BPP, log2bpp)) != nullptr)
        goto sprite_put_cleanup;

    if (log2bpp == 4u || log2bpp == 5u) {
        if ((core_job_ws->info_features & 1u) == 0u) {
            err = sprite_make32Ktable(spriteMode, ps_ws, &table);
            if (err) {
                goto sprite_put_cleanup;
            }
            spriteMode = medusa_same_dpi_g256_mode(spriteMode);
        }
    }
#endif

    {
        int32_t scale_x = 1;
        int32_t scale_y = 1;
        int32_t scale_x_div = 1;
        int32_t scale_y_div = 1;
        if (scale_factors != NULL && scale_factors != (const int32_t *)-1) {
            scale_x = scale_factors[0];
            scale_y = scale_factors[1];
            scale_x_div = scale_factors[2];
            scale_y_div = scale_factors[3];
        }

        int64_t pixel_scale_x = (int64_t)scale_x * (1 << core_job_ws->currxeig);
        int64_t pixel_scale_y = (int64_t)scale_y * (1 << core_job_ws->curryeig);
        pixel_scale_x = scale_x_div ? (pixel_scale_x / scale_x_div) : pixel_scale_x;
        pixel_scale_y = scale_y_div ? (pixel_scale_y / scale_y_div) : pixel_scale_y;

        int64_t draw_w = (int64_t)spriteWidth * pixel_scale_x;
        int64_t draw_h = (int64_t)spriteHeight * pixel_scale_y;

        err = output_numberspace((int32_t)draw_w, ps_ws);
        if (err) {
            goto sprite_put_cleanup;
        }
        err = output_numberspace(0, ps_ws);
        if (err) {
            goto sprite_put_cleanup;
        }
        err = output_numberspace(0, ps_ws);
        if (err) {
            goto sprite_put_cleanup;
        }
        err = output_numberspace((int32_t)draw_h, ps_ws);
        if (err) {
            goto sprite_put_cleanup;
        }
        err = output_numberspace(0, ps_ws);
        if (err) {
            goto sprite_put_cleanup;
        }
        err = output_numberspace(0, ps_ws);
        if (err) {
            goto sprite_put_cleanup;
        }
        err = output_immstring("cm\n", ps_ws);
        if (err) {
            goto sprite_put_cleanup;
        }
    }

    err = sprite_commonoutput(reason, sprite_area, sprite_name_or_ptr,
                              spriteWidth, spriteHeight, spriteMode,
                              table, action, 0,
                              core_ws);
    if (err) {
        goto sprite_put_cleanup;
    }

    err = output_grestore(ps_job_ws, ps_ws);

sprite_put_cleanup:
#if Medusa
    (void)sprite_free32Ktable(ps_ws);
#endif
    core_ws->passthrough = old_passthrough;
    return err;
}

_kernel_oserror *sprite_mask(uint32_t reason,
                            const void *sprite_area,
                            const void *sprite_name_or_ptr,
                            int32_t x,
                            int32_t y,
                            uint32_t gcol_action,
                            const int32_t *scale,
                            const void *trans_table,
                            CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    (void)gcol_action;
    (void)trans_table;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;

    bool mask_exists;
    uint32_t spriteWidth;
    uint32_t spriteHeight;
    uint32_t spriteMode;

    ps_job_ws->sourceclip_x = 0;
    ps_job_ws->sourceclip_y = 0;

    uint8_t old_passthrough = core_ws->passthrough;
    ps_ws->globaltempws[sprpassthrough] = old_passthrough;
    core_ws->passthrough = (uint8_t)(old_passthrough | passthrough_spr);

#if PSCoordSpeedUps
    err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        goto sprite_mask_cleanup;
    }
    err = colour_ensure(core_ws);
    if (err) {
        goto sprite_mask_cleanup;
    }
#endif
    err = output_gsave(ps_job_ws, ps_ws);
    if (err) {
        goto sprite_mask_cleanup;
    }

    err = sprite_translateby(x, y, ps_ws);
    if (err) {
        goto sprite_mask_cleanup;
    }

    uint32_t r[8];
    r[0] = (reason & ~0xFFu) | SpriteReason_ReadSpriteSize;
    r[1] = (uint32_t)(uintptr_t)sprite_area;
    r[2] = (uint32_t)(uintptr_t)sprite_name_or_ptr;
    if ((err = XOS_SpriteOpB8(r, r)) != nullptr)
        goto sprite_mask_cleanup;

    spriteWidth = r[3];
    spriteHeight = r[4];
    mask_exists = r[5] == 1;
    spriteMode = r[6];

    if (spriteWidth == 0u || spriteHeight == 0u) {
        err = output_grestore(ps_job_ws, ps_ws);
        goto sprite_mask_cleanup;
    }

    (void)scale;
    {
        int32_t scale_x = 1;
        int32_t scale_y = 1;
        int32_t scale_x_div = 1;
        int32_t scale_y_div = 1;
        if (scale != NULL && scale != (const int32_t *)-1) {
            scale_x = scale[0];
            scale_y = scale[1];
            scale_x_div = scale[2];
            scale_y_div = scale[3];
        }

        int64_t pixel_scale_x = (int64_t)scale_x * (1 << core_job_ws->currxeig);
        int64_t pixel_scale_y = (int64_t)scale_y * (1 << core_job_ws->curryeig);
        pixel_scale_x = scale_x_div ? (pixel_scale_x / scale_x_div) : pixel_scale_x;
        pixel_scale_y = scale_y_div ? (pixel_scale_y / scale_y_div) : pixel_scale_y;

        int64_t draw_w = (int64_t)spriteWidth * pixel_scale_x;
        int64_t draw_h = (int64_t)spriteHeight * pixel_scale_y;

        err = output_numberspace((int32_t)draw_w, ps_ws);
        if (err) {
            goto sprite_mask_cleanup;
        }
        err = output_numberspace(0, ps_ws);
        if (err) {
            goto sprite_mask_cleanup;
        }
        err = output_numberspace(0, ps_ws);
        if (err) {
            goto sprite_mask_cleanup;
        }
        err = output_numberspace((int32_t)draw_h, ps_ws);
        if (err) {
            goto sprite_mask_cleanup;
        }
        err = output_numberspace(0, ps_ws);
        if (err) {
            goto sprite_mask_cleanup;
        }
        err = output_numberspace(0, ps_ws);
        if (err) {
            goto sprite_mask_cleanup;
        }
        err = output_immstring("cm\n", ps_ws);
        if (err) {
            goto sprite_mask_cleanup;
        }
    }

    err = sprite_mask_commonoutput(reason, sprite_area, sprite_name_or_ptr,
                                   spriteWidth, spriteHeight, spriteMode,
                                   mask_exists, 0,
                                   core_ws);
    if (err) {
        goto sprite_mask_cleanup;
    }

    err = output_grestore(ps_job_ws, ps_ws);

sprite_mask_cleanup:
    core_ws->passthrough = old_passthrough;
    return err;
}
