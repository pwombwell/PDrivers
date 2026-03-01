#include "PDriverPS/Sprite.h"

#include <stddef.h>

#include "Core/ColTrans.h"
#include "Core/Constants.h"
#include "Core/Sprite.h"
#include "Core/OS.h"
#include "PDriverPS/Colour.h"
#include "PDriverPS/GlobalWS.h"
#include "PDriverPS/JobWS.h"
#include "PDriverPS/PDriverPS.h"
#include "PDriverPS/Private.h"

extern const uint32_t ModHandReason_Claim;
extern const uint32_t ModHandReason_Free;

#if Medusa
extern const uint32_t SpriteType_New16bpp;
extern const uint32_t SpriteType_New32bpp;
#endif
/* Helpers from Core/Colour. */
extern uint32_t pixval_lookup(uint32_t pixval, const CoreJobWorkspace *core_job_ws);

/* External helpers. */
_kernel_oserror *pdriver_escape_error(void);
#if Medusa
uint32_t medusa_same_dpi_g256_mode(uint32_t mode_word);
#endif

static const char sprite_name[] = "tmp";
#if Medusa
static const char spritemsk_name[] = "msk";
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

typedef struct SpriteHeader {
    uint32_t next;
    uint8_t name[12];
    uint32_t width;
    uint32_t height;
    uint32_t left;
    uint32_t right;
    uint32_t image_offset;
    uint32_t mask_offset;
    uint32_t mode;
} SpriteHeader;

static uint32_t sprite_ror(uint32_t value, uint32_t shift) {
    shift &= 31u;
    if (shift == 0u) {
        return value;
    }
    return (value >> shift) | (value << (32u - shift));
}

static _kernel_oserror *sprite_checkR5bit4(uint32_t reason,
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
                                        PDriverPSGlobalWorkspace *ps_ws) {
    if ((dx | dy) == 0) {
        return NULL;
    }
    _kernel_oserror *err = output_coordpair(dx, dy, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("T\n", ps_ws);
}

#if Medusa
void sprite_clear32Ktable(PDriverPSGlobalWorkspace *ps_ws) {
    ps_ws->colourtrans32K[1] = 0;
}

_kernel_oserror *sprite_free32Ktable(PDriverPSGlobalWorkspace *ps_ws) {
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
                                PDriverPSGlobalWorkspace *ps_ws) {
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

static _kernel_oserror *sprite_getspriteaddress(uint32_t *reason_io,
                                               const void **sprite_area_io,
                                               const void **sprite_name_or_ptr_io)
{
    _kernel_oserror *err;
    uint32_t reason = *reason_io;
    OS_SpriteOp::Flags flags = (OS_SpriteOp::Flags)(reason & (0x100u | 0x200u));
    const OS_SpriteOp::Area *area =
        (const OS_SpriteOp::Area *)*sprite_area_io;
    OS_SpriteOp::Id id((const char *)*sprite_name_or_ptr_io);
    if ((flags & OS_SpriteOp::Flags_Ptr) != 0u) {
        id = OS_SpriteOp::Id((const OS_SpriteOp::Header *)*sprite_name_or_ptr_io);
    }

    if ((flags & (OS_SpriteOp::Flags_UserArea | OS_SpriteOp::Flags_Ptr)) == 0u) {
        // Is it "system sprite pool" (dyn area 3)
        void *sys_area;
        if ((err = XOS_ReadDynamicArea(3, &sys_area)) != nullptr)
            return err;

        area = (const OS_SpriteOp::Area *)sys_area;
        flags = OS_SpriteOp::Flags(flags | OS_SpriteOp::Flags_UserArea);
    }

    OS_SpriteOp::Header *header;
    if ((err = OS_SpriteOp::xselectSprite(flags, area, id, header)) != nullptr)
        return err;

    *reason_io = (*reason_io & ~(0x100u | 0x200u)) | (uint32_t)flags;
    *sprite_area_io = (const void *)area;
    *sprite_name_or_ptr_io = (const void *)header;

    return nullptr;
}

_kernel_oserror *sprite_output32bpp(OS_SpriteOp::Flags flags,
                                   const OS_SpriteOp::Area* area,
                                   OS_SpriteOp::Id id,
                                   uint32_t width_pixels,
                                   uint32_t height_pixels,
                                   uint32_t mask_flag,
                                   PDriverPSJobWorkspace *ps_job_ws,
                                   PDriverPSGlobalWorkspace *ps_ws) {
    uint32_t reason = (uint32_t)flags;
    const void *sprite_area = (const void *)area;
    const void *sprite_name_or_ptr = (flags & OS_SpriteOp::Flags_Ptr) != 0u
                                         ? (const void *)id.toHeader()
                                         : (const void *)id.toName();
    const void *sprite_ptr = sprite_name_or_ptr;
    _kernel_oserror *err = sprite_getspriteaddress(&reason, &sprite_area, &sprite_ptr);
    if (err) {
        return err;
    }

    if (ps_job_ws->joblevel2 != 0u) {
        err = ascii85_begin(ps_ws);
        if (err) {
            return err;
        }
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
    if ((err = XOS_ReadModeVariable(hdr->mode,
                                    VduExt_ModeFlags,
                                    mode_flags)) != nullptr)
        return err;
   
    mode_flags &= ModeFlag_DataFormatFamily_Mask | ModeFlag_DataFormatSub_RGB;

    uint32_t mask_row_bytes = 0;
    if (mask) {
        bool hasMask;
        int sprite_width;
        int sprite_height;
        OS::Mode sprite_mode;
        OS_SpriteOp::Flags flags = (OS_SpriteOp::Flags)(reason & (0x100u | 0x200u));
        if ((err = OS_SpriteOp::xreadSpriteInfo(flags,
                    (const OS_SpriteOp::Area *)sprite_area,
                    OS_SpriteOp::Id((const OS_SpriteOp::Header *)sprite_ptr),
                    sprite_width, sprite_height, hasMask, sprite_mode)) != nullptr)
            return err;

        mask_row_bytes = (((uint32_t)sprite_width + 31u) >> 5) * 4u;
    }

    uint32_t row_index = hdr->height - (uint32_t)ps_job_ws->sourceclip_y;
    image += row_index * image_row_bytes;
    if (mask) {
        mask += row_index * mask_row_bytes;
    }

    err = output_coordpair((int32_t)width_pixels, (int32_t)height_pixels, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("S32\n", ps_ws);
    if (err) {
        return err;
    }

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

            if (ps_job_ws->joblevel2 != 0u) {
                err = ascii85_byte((uint8_t)(pixel & 0xFFu), ps_ws);
                if (err) {
                    return err;
                }
                err = ascii85_byte((uint8_t)((pixel >> 8) & 0xFFu), ps_ws);
                if (err) {
                    return err;
                }
                err = ascii85_byte((uint8_t)((pixel >> 16) & 0xFFu), ps_ws);
                if (err) {
                    return err;
                }
            } else {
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
            }

            pixel_index++;
            if (mask && (pixel_index & 31u) == 0u) {
                mask_word = *(const uint32_t *)mask_ptr;
                mask_ptr += 4;
            }

            if (ps_job_ws->joblevel2 == 0u && (pixel_index & 31u) == 0u) {
                err = output_character('\n', ps_ws);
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

    if (ps_job_ws->joblevel2 != 0u) {
        return ascii85_end(ps_ws);
    }
    return output_character('\n', ps_ws);
}

_kernel_oserror *sprite_output16bpp(OS_SpriteOp::Flags flags,
                                   const OS_SpriteOp::Area* area,
                                   OS_SpriteOp::Id id,
                                   uint32_t width_pixels,
                                   uint32_t height_pixels,
                                   uint32_t mask_flag,
                                   PDriverPSJobWorkspace *ps_job_ws,
                                   PDriverPSGlobalWorkspace *ps_ws) {
    uint32_t reason = (uint32_t)flags;
    const void *sprite_area = (const void *)area;
    const void *sprite_name_or_ptr = (flags & OS_SpriteOp::Flags_Ptr) != 0u
                                         ? (const void *)id.toHeader()
                                         : (const void *)id.toName();
    const void *sprite_ptr = sprite_name_or_ptr;
    _kernel_oserror *err = sprite_getspriteaddress(&reason, &sprite_area, &sprite_ptr);
    if (err) {
        return err;
    }

    if (ps_job_ws->joblevel2 != 0u) {
        err = ascii85_begin(ps_ws);
        if (err) {
            return err;
        }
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
        bool hasMask;
        int sprite_width;
        int sprite_height;
        OS::Mode sprite_mode;
        OS_SpriteOp::Flags flags = (OS_SpriteOp::Flags)(reason & (0x100u | 0x200u));
        if ((err = OS_SpriteOp::xreadSpriteInfo(flags,
                    (const OS_SpriteOp::Area *)sprite_area,
                    OS_SpriteOp::Id((const OS_SpriteOp::Header *)sprite_ptr),
                    sprite_width, sprite_height, hasMask, sprite_mode)) != nullptr)
            return err;

        mask_row_bytes = (((uint32_t)sprite_width + 31u) >> 5) * 4u;
    }

    uint32_t row_index = hdr->height - (uint32_t)ps_job_ws->sourceclip_y;
    image += row_index * image_row_bytes;
    if (mask) {
        mask += row_index * mask_row_bytes;
    }

    err = output_coordpair((int32_t)width_pixels, (int32_t)height_pixels, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("S32\n", ps_ws);
    if (err) {
        return err;
    }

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

            if (ps_job_ws->joblevel2 != 0u) {
                err = ascii85_byte((uint8_t)(pixel & 0xFFu), ps_ws);
                if (err) {
                    return err;
                }
                err = ascii85_byte((uint8_t)((pixel >> 8) & 0xFFu), ps_ws);
                if (err) {
                    return err;
                }
                err = ascii85_byte((uint8_t)((pixel >> 16) & 0xFFu), ps_ws);
                if (err) {
                    return err;
                }
            } else {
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

            if (ps_job_ws->joblevel2 == 0u && (pixel_index & 31u) == 0u) {
                err = output_character('\n', ps_ws);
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

    if (ps_job_ws->joblevel2 != 0u) {
        return ascii85_end(ps_ws);
    }
    return output_character('\n', ps_ws);
}
#endif

static _kernel_oserror *sprite_setcolour(uint32_t *colourbounds_base,
                                        uint32_t *colourbounds_entry,
                                        const void *trans_table,
                                        CoreGlobalWorkspace *core_ws) {
    (void)colourbounds_base;
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;

    uint32_t pixval = (uint32_t)((uintptr_t)colourbounds_entry -
                                 (uintptr_t)colourbounds_base);

    uint32_t rgb;
    if (trans_table == NULL) {
        rgb = pixval_lookup(pixval >> 2, core_job_ws);
    } else {
        uintptr_t table = (uintptr_t)trans_table;
#if PSAllowHighTables
        if ((table & (1u << 0)) != 0u) {
            table &= ~(uintptr_t)(1u << 0);
            rgb = ((const uint32_t *)table)[pixval >> 1];
        } else {
#else
        if ((table & (1u << 31)) != 0u) {
            table &= ~(uintptr_t)(1u << 31);
            rgb = ((const uint32_t *)table)[pixval >> 1];
        } else {
#endif
#if Medusa
            if (table == (uintptr_t)&ps_ws->colourtrans32K[0]) {
                uint32_t grey = (pixval >> 2) & 0xFFu;
                rgb = grey | (grey << 8) | (grey << 16);
            } else
#endif
            {
                uint8_t value = ((const uint8_t *)table)[pixval >> 2];
                if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) != 0) {
                    rgb = ps_job_ws->pixelvalues[value];
                } else {
                    rgb = value | (value << 8) | (value << 16);
                }
            }
        }
    }

    _kernel_oserror *err = colour_setrealrgb(rgb, core_ws);
    if (err) {
        return err;
    }
#if PSCoordSpeedUps
    return colour_ensure(core_ws);
#else
    return NULL;
#endif
}

static _kernel_oserror *sprite_scaling(uint32_t sprite_mode,
                                      const int32_t *scale_factors,
                                      CoreJobWorkspace *core_job_ws,
                                      PDriverPSGlobalWorkspace *ps_ws,
                                      uint32_t *log2bpc_out)
{
    int32_t scale_x = 1;
    int32_t scale_y = 1;
    int32_t scale_x_div = 1;
    int32_t scale_y_div = 1;
    _kernel_oserror* err;

    if (scale_factors != NULL && scale_factors != (const int32_t *)-1) {
        scale_x = scale_factors[0];
        scale_y = scale_factors[1];
        scale_x_div = scale_factors[2];
        scale_y_div = scale_factors[3];
    }

    uint32_t log2bpc;
    if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_Log2BPC, log2bpc)) != nullptr)
        return err;

    scale_x_div <<= (int32_t)log2bpc;
    if (log2bpc_out) {
        *log2bpc_out = log2bpc;
    }

    scale_x <<= core_job_ws->currxeig;
    scale_y <<= core_job_ws->curryeig;

    err = output_coordpair(scale_x, scale_x_div, ps_ws);
    if (err) {
        return err;
    }
    err = output_coordpair(scale_y, scale_y_div, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("SS\n", ps_ws);
    if (err) {
        return err;
    }

    uint32_t log2bpp;
    if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_Log2BPP, log2bpp)) != nullptr)
        return err;

    uint32_t bits_per_pixel = 1u << log2bpp;
    err = output_numberspace((int32_t)bits_per_pixel, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("SM\n", ps_ws);
}

static _kernel_oserror *sprite_createtempsprite(uint32_t sprite_mode,
                                               uint32_t log2bpc,
                                               PDriverPSGlobalWorkspace *ps_ws)
{
    uint32_t width_pixels = 0x100u >> log2bpc;
    _kernel_oserror* err;

    if ((err = XOS_SpriteInitArea(&ps_ws->sprarea.header)) != nullptr)
        return err;

    uint32_t r[8];
    r[0] = 0x100u + SpriteReason_CreateSprite;
    r[2] = (uint32_t)(uintptr_t)sprite_name;
    r[3] = 0;
    r[4] = width_pixels;
    r[5] = 64;
    r[6] = sprite_mode;
    if ((err = XOS_SpriteOpB8(r, r)) != nullptr)
        return err;

#if Medusa
    r[2] = (uint32_t)(uintptr_t)spritemsk_name;
    if ((err = XOS_SpriteOpB8(r, r)) != nullptr)
        return err;
#else
    r[0] = 0x100u + SpriteReason_CreateMask;
    if ((err = XOS_SpriteOp(r, r)) != nullptr)
        return err;
#endif

    r[0] = 0x100u + SpriteReason_SelectSprite;
#if Medusa
    r[2] = (uint32_t)(uintptr_t)spritemsk_name;
    if ((err = XOS_SpriteOpB8(r, r)) != nullptr)
        return err;

    ps_ws->spritemskaddress = r[2];
#endif
    r[2] = (uint32_t)(uintptr_t)sprite_name;
    if ((err = XOS_SpriteOpB8(r, r)) != nullptr)
        return err;

    *(uint32_t *)(ps_ws->globaltempws + spriteaddress) = r[2];

    return nullptr;
}

#if PSSprRLEncode
static _kernel_oserror *sprite_outputstring(PDriverPSGlobalWorkspace *ps_ws) {
    uint8_t *temp = ps_ws->globaltempws;
    uint32_t length = temp[sprstringlen];
    if (length == 0u) {
        return NULL;
    }

    _kernel_oserror *err = output_numberspace((int32_t)length, ps_ws);
    if (err) {
        return err;
    }

    const uint8_t *str = temp + sprstring;
#if PSSprRLMaxStr > 32
    uint32_t line_count = 33u;
#endif

    for (uint32_t i = 0; i < length; ++i) {
#if PSSprRLMaxStr > 32
        if (--line_count == 0u) {
            err = output_character('\n', ps_ws);
            if (err) {
                return err;
            }
            err = sprite_check_escape();
            if (err) {
                return err;
            }
            line_count = 32u;
        }
#endif
        err = output_hexbyte(str[i], ps_ws);
        if (err) {
            return err;
        }
    }

    err = output_character('\n', ps_ws);
    if (err) {
        return err;
    }
    err = sprite_check_escape();
    if (err) {
        return err;
    }

    temp[sprstringlen] = 0;
    return NULL;
}

static _kernel_oserror *sprite_outputrun(uint8_t value,
                                        uint32_t count,
                                    PDriverPSGlobalWorkspace *ps_ws) {
    int32_t neg = -(int32_t)count;
    _kernel_oserror *err = output_numberspace(neg, ps_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)value, ps_ws);
    if (err) {
        return err;
    }
    err = output_character('\n', ps_ws);
    if (err) {
        return err;
    }
    return sprite_check_escape();
}

static _kernel_oserror *sprite_outputstring_L2(PDriverPSGlobalWorkspace *ps_ws) {
    uint8_t *temp = ps_ws->globaltempws;
    uint32_t length = temp[sprstringlen];
    if (length == 0u) {
        return NULL;
    }

    _kernel_oserror *err = ascii85_byte((uint8_t)(length - 1u), ps_ws);
    if (err) {
        return err;
    }
    err = ascii85_block(temp + sprstring, length, ps_ws);
    if (err) {
        return err;
    }
    temp[sprstringlen] = 0;
    return NULL;
}

static _kernel_oserror *sprite_outputrun_L2(uint8_t value,
                                           uint32_t count,
                                        PDriverPSGlobalWorkspace *ps_ws) {
    while (count > 0u) {
        uint32_t run = count > 128u ? 128u : count;
        uint8_t len_byte = (uint8_t)(257u - run);
        _kernel_oserror *err = ascii85_byte(len_byte, ps_ws);
        if (err) {
            return err;
        }
        err = ascii85_byte(value, ps_ws);
        if (err) {
            return err;
        }
        count -= run;
    }
    return sprite_check_escape();
}

static _kernel_oserror *sprite_outputbyte_L2(uint32_t value,
                                            PDriverPSGlobalWorkspace *ps_ws) {
    uint8_t *temp = ps_ws->globaltempws;
    uint8_t last = temp[sprlastbyte];
    uint8_t stringlen = temp[sprstringlen];
    uint32_t repeatcount = *(uint32_t *)(temp + sprrepeatcount);

    if (value == last) {
        repeatcount += 1u;
    } else {
        uint32_t total = repeatcount + stringlen;
        if (total <= PSSprRLMaxStrL2 && repeatcount <= (PSSprRLMinRunL2 + 1u)) {
            goto sprite_outputbyte_L2_extend;
        }

        _kernel_oserror *err = sprite_outputstring_L2(ps_ws);
        if (err) {
            return err;
        }
        stringlen = 0;

        if (repeatcount < PSSprRLMinRunL2) {
            goto sprite_outputbyte_L2_extend;
        }

        err = sprite_outputrun_L2(last, repeatcount, ps_ws);
        if (err) {
            return err;
        }

        last = (uint8_t)value;
        repeatcount = 1u;
        goto sprite_outputbyte_L2_store;
    }

    goto sprite_outputbyte_L2_store;

sprite_outputbyte_L2_extend: {
        uint8_t *str = temp + sprstring;
        while (repeatcount > 0u) {
            str[stringlen++] = last;
            repeatcount -= 1u;
        }
        last = (uint8_t)value;
        repeatcount = 1u;
    }

sprite_outputbyte_L2_store:
    temp[sprlastbyte] = last;
    temp[sprstringlen] = stringlen;
    *(uint32_t *)(temp + sprrepeatcount) = repeatcount;
    return NULL;
}

static _kernel_oserror *sprite_outputbyte(uint32_t value,
                                         PDriverPSJobWorkspace *ps_job_ws,
                                         PDriverPSGlobalWorkspace *ps_ws) {
    if (ps_job_ws->joblevel2 != 0u) {
        return sprite_outputbyte_L2(value, ps_ws);
    }

    uint8_t *temp = ps_ws->globaltempws;
    uint8_t last = temp[sprlastbyte];
    uint8_t stringlen = temp[sprstringlen];
    uint32_t repeatcount = *(uint32_t *)(temp + sprrepeatcount);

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
        _kernel_oserror *err = sprite_outputstring(ps_ws);
        if (err) {
            return err;
        }
        stringlen = 0;
    }

    if (repeatcount < PSSprRLMinRun) {
        goto sprite_outputbyte_extend;
    }

    {
        _kernel_oserror *err = sprite_outputrun(last, repeatcount, ps_ws);
        if (err) {
            return err;
        }
    }

    last = (uint8_t)value;
    repeatcount = 1u;
    goto sprite_outputbyte_store;

sprite_outputbyte_extend: {
        uint8_t *str = temp + sprstring;
        while (repeatcount > 0u) {
            str[stringlen++] = last;
            repeatcount -= 1u;
        }
        last = (uint8_t)value;
        repeatcount = 1u;
    }

sprite_outputbyte_store:
    temp[sprlastbyte] = last;
    temp[sprstringlen] = stringlen;
    *(uint32_t *)(temp + sprrepeatcount) = repeatcount;
    return NULL;
}

static _kernel_oserror *sprite_putmaskbyte(uint32_t *outbits,
                                          PDriverPSJobWorkspace *ps_job_ws,
                                          PDriverPSGlobalWorkspace *ps_ws) {
    uint8_t value = (uint8_t)((*outbits >> 24) & 0xFFu);
#if PSSprInverted
    value ^= 0xFFu;
#endif
    *outbits &= 0x00FFFFFFu;
    *outbits |= 0x01000000u;
    return sprite_outputbyte(value, ps_job_ws, ps_ws);
}

static _kernel_oserror *sprite_endoutput(PDriverPSJobWorkspace *ps_job_ws,
                                        PDriverPSGlobalWorkspace *ps_ws) {
    _kernel_oserror *err;
    if (ps_job_ws->joblevel2 != 0u) {
        err = sprite_outputbyte(0x100u, ps_job_ws, ps_ws);
        if (err) {
            return err;
        }
        err = sprite_outputstring_L2(ps_ws);
        if (err) {
            return err;
        }
        err = ascii85_byte(128u, ps_ws);
        if (err) {
            return err;
        }
        return ascii85_end(ps_ws);
    }

    err = sprite_outputbyte(0x100u, ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
    return sprite_outputstring(ps_ws);
}
#else
static _kernel_oserror *sprite_putmaskbyte(uint32_t *outbits,
                                          PDriverPSJobWorkspace *ps_job_ws,
                                          PDriverPSGlobalWorkspace *ps_ws) {
    (void)ps_job_ws;
    uint8_t value = (uint8_t)((*outbits >> 24) & 0xFFu);
#if PSSprInverted
    value ^= 0xFFu;
#endif
    *outbits &= 0x00FFFFFFu;
    *outbits |= 0x01000000u;
    return output_hexbyte(value, ps_ws);
}
#endif

static _kernel_oserror *sprite_putchunk_allatonce(const uint8_t *data_base,
                                                 int32_t width_bits,
                                                 uint32_t bits_per_pixel,
                                                 const void *trans_table,
                                                 uint32_t pixel_mask,
                                                 int32_t height,
                                                CoreJobWorkspace *core_job_ws,
                                                 PDriverPSJobWorkspace *ps_job_ws,
                                                 PDriverPSGlobalWorkspace *ps_ws) {
    uint32_t log2bpp = *(uint32_t *)(ps_ws->globaltempws + spritelog2bpp);
    int32_t width_pixels = width_bits >> (int32_t)log2bpp;

    _kernel_oserror *err = output_coordpair(width_pixels, height, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("SN\n", ps_ws);
    if (err) {
        return err;
    }

#if PSSprRLEncode
    if (ps_job_ws->joblevel2 != 0u) {
        err = ascii85_begin(ps_ws);
        if (err) {
            return err;
        }
    }
    ps_ws->globaltempws[sprstringlen] = 0;
    *(uint32_t *)(ps_ws->globaltempws + sprrepeatcount) = 0;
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
            if (trans_table == NULL) {
                uint32_t rgb = pixval_lookup(pixval, core_job_ws);
                grey = colour_rgbtogrey(rgb);
            } else {
                uintptr_t table = (uintptr_t)trans_table;
#if Medusa
                if (table == (uintptr_t)&ps_ws->colourtrans32K[0]) {
                    grey = pixval;
                } else
#endif
                {
#if PSAllowHighTables
                    if ((table & (1u << 0)) == 0u) {
                        grey = ((const uint8_t *)table)[pixval];
                    } else {
                        table &= ~(uintptr_t)(1u << 0);
                        uint32_t rgb = ((const uint32_t *)table)[pixval * 2u];
                        grey = colour_rgbtogrey(rgb);
                    }
#else
                    if ((table & (1u << 31)) == 0u) {
                        grey = ((const uint8_t *)table)[pixval];
                    } else {
                        table &= ~(uintptr_t)(1u << 31);
                        uint32_t rgb = ((const uint32_t *)table)[pixval * 2u];
                        grey = colour_rgbtogrey(rgb);
                    }
#endif
                }
            }

#if PSSprRLEncode
            err = sprite_outputbyte(grey, ps_job_ws, ps_ws);
            if (err) {
                return err;
            }
#else
            if (--line_count == 0) {
                err = output_character('\n', ps_ws);
                if (err) {
                    return err;
                }
                err = sprite_check_escape();
                if (err) {
                    return err;
                }
                line_count = 32;
            }
            err = output_hexbyte((uint8_t)grey, ps_ws);
            if (err) {
                return err;
            }
#endif

            bit += (int32_t)bits_per_pixel;
            word >>= bits_per_pixel;
        }

#if !PSSprRLEncode
        err = output_character('\n', ps_ws);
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
    err = sprite_endoutput(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
#endif
    return NULL;
}

static _kernel_oserror *sprite_fillboundingbox(uint32_t *colourbounds_base,
                                              uint32_t *colourbounds_entry,
                                              const void *trans_table,
                                            CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;

    _kernel_oserror *err = sprite_setcolour(colourbounds_base, colourbounds_entry,
                                           trans_table, core_ws);
    if (err) {
        return err;
    }
    err = output_gsave(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }

    uint32_t entry = *colourbounds_entry;
    int32_t left = (int32_t)(entry >> 24);
    int32_t right = (int32_t)((entry >> 8) & 0xFFu);
    int32_t bottom = (int32_t)((entry >> 16) & 0xFFu);
    int32_t top = (int32_t)(entry & 0xFFu);

    err = sprite_translateby(left, bottom, ps_ws);
    if (err) {
        return err;
    }

    int32_t height = top - bottom + 1;
    int32_t width_bits = right - left;
    uint32_t log2bpp = *(uint32_t *)(ps_ws->globaltempws + spritelog2bpp);
    int32_t width_pixels = (width_bits >> (int32_t)log2bpp) + 1;

    err = output_coordpair(width_pixels, height, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("SF ", ps_ws);
    if (err) {
        return err;
    }
    return output_grestore(ps_job_ws, ps_ws);
}

static _kernel_oserror *sprite_putplane(const uint8_t *data_base,
                                       const uint8_t *mask_base,
                                       uint32_t *colourbounds_base,
                                       uint32_t *colourbounds_entry,
                                       uint32_t bits_per_pixel,
                                       uint32_t pixel_mask,
                                       uint32_t mask_flags,
                                       const void *trans_table,
                                    CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;

    _kernel_oserror *err = sprite_setcolour(colourbounds_base, colourbounds_entry,
                                           trans_table, core_ws);
    if (err) {
        return err;
    }
    err = output_gsave(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }

    uint32_t pixval = (uint32_t)(colourbounds_entry - colourbounds_base);

    uint32_t entry = *colourbounds_entry;
    int32_t left = (int32_t)(entry >> 24);
    int32_t right = (int32_t)((entry >> 8) & 0xFFu);
    int32_t bottom = (int32_t)((entry >> 16) & 0xFFu);
    int32_t top = (int32_t)(entry & 0xFFu);

    err = sprite_translateby(left, bottom, ps_ws);
    if (err) {
        return err;
    }

    const uint8_t *data_row = data_base - (bottom * 32);
    const uint8_t *mask_row = mask_base - (bottom * 32);

    int32_t height = top - bottom + 1;
    int32_t width_bits = right - left;
    uint32_t log2bpp = *(uint32_t *)(ps_ws->globaltempws + spritelog2bpp);
    int32_t width_pixels = (width_bits >> (int32_t)log2bpp) + 1;

    err = output_coordpair(width_pixels, height, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("S1\n", ps_ws);
    if (err) {
        return err;
    }

#if PSSprRLEncode
    if (ps_job_ws->joblevel2 != 0u) {
        err = ascii85_begin(ps_ws);
        if (err) {
            return err;
        }
    }
    ps_ws->globaltempws[sprstringlen] = 0;
    *(uint32_t *)(ps_ws->globaltempws + sprrepeatcount) = 0;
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
            if ((mask_flags & 0x10000u) != 0u) {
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
                err = sprite_putmaskbyte(&outbits, ps_job_ws, ps_ws);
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
                err = sprite_putmaskbyte(&outbits, ps_job_ws, ps_ws);
                if (err) {
                    return err;
                }
                break;
            }
        }

#if !PSSprRLEncode
        err = output_character('\n', ps_ws);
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
    err = sprite_endoutput(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
    return output_grestore(ps_job_ws, ps_ws);
#else
    return output_grestore(ps_job_ws, ps_ws);
#endif
}

static _kernel_oserror *sprite_putchunk(uint32_t reason,
                                       const OS_SpriteOp::Area* area,
                                       OS_SpriteOp::Id id,
                                       int32_t right_edge,
                                       int32_t top_edge,
                                       int32_t width_pixels,
                                       uint32_t sprite_mode,
                                       const void *trans_table,
                                       uint32_t mask_flag,
                                       int32_t height_pixels,
                                       CoreGlobalWorkspace *core_ws)
{
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    int colour_count = 0;

    int32_t left = right_edge - width_pixels;
    int32_t bottom = top_edge - height_pixels;

    int32_t plot_x = -left - ps_job_ws->sourceclip_x;
    int32_t plot_y = -bottom - ps_job_ws->sourceclip_y;

    _kernel_oserror *err;

    uint32_t xEigF, yEigF;
    if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_XEigFactor, xEigF)) != nullptr)
        return err;
    if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_YEigFactor, yEigF)) != nullptr)
        return err;

    plot_x <<= (int32_t)xEigF;
    plot_y <<= (int32_t)yEigF;

    uint32_t sprite_addr = *(uint32_t *)(ps_ws->globaltempws + spriteaddress);

    uint32_t in[4], out[4];
    in[0] = 0x200u + SpriteReason_SwitchOutputToSprite;
    in[1] = (uint32_t)(uintptr_t)&ps_ws->sprarea;
    in[2] = sprite_addr;
    in[3] = 0;
    if ((err = XOS_SpriteOpB4(in, out)) != nullptr)
        return err;

    uint32_t *olds = (uint32_t *)(ps_ws->globaltempws + oldspritestate);
    olds[0] = out[0];
    olds[1] = out[1];
    olds[2] = out[2];
    olds[3] = out[3];

    uint32_t put[8];
    put[0] = (reason & ~0xFFu) | SpriteReason_PutSpriteUserCoords;
    put[1] = (uint32_t)(uintptr_t)area;
    put[2] = (reason & OS_SpriteOp::Flags_Ptr) != 0u
                 ? (uint32_t)(uintptr_t)id.toHeader()
                 : (uint32_t)(uintptr_t)id.toName();
    put[3] = (uint32_t)plot_x;
    put[4] = (uint32_t)plot_y;
    put[5] = 0;
    put[6] = sprite_mode;
    put[7] = (uint32_t)(uintptr_t)trans_table;
    if ((err = XOS_SpriteOpB8(put)) != nullptr)
        goto sprite_putchunk_restore;

    if (mask_flag != 0u) {
        uint32_t in8[8];

#ifdef Medusa
        in[0] = 0x200u + SpriteReason_SwitchOutputToSprite;
        in[1] = (uint32_t)(uintptr_t)&ps_ws->sprarea;
        in[2] = ps_ws->spritemskaddress;
#else
        in[0] = 0x200u + SpriteReason_SwitchOutputToMask;
        in[1] = (uint32_t)(uintptr_t)ps_ws->sprarea;
        in[2] = sprite_addr;
#endif
        in[3] = 0;
        if ((err = XOS_SpriteOpB4(in, out)) != nullptr)
            goto sprite_putchunk_restore;

        if ((err = XOS_WriteI(16u)) != nullptr)
            goto sprite_putchunk_restore;
        if ((err = XOS_WriteI(18u)) != nullptr)
            goto sprite_putchunk_restore;
        if ((err = XOS_WriteI(4u)) != nullptr)
            goto sprite_putchunk_restore;
        if ((err = XOS_WriteI(128u)) != nullptr)
            goto sprite_putchunk_restore;

        in8[0] = (reason & ~0xFFu) | SpriteReason_PlotMaskScaled;
        in8[1] = (uint32_t)(uintptr_t)area;
        in8[2] = (reason & OS_SpriteOp::Flags_Ptr) != 0u
                     ? (uint32_t)(uintptr_t)id.toHeader()
                     : (uint32_t)(uintptr_t)id.toName();
        in8[3] = plot_x;
        in8[4] = plot_y;
        in8[5] = 0;
        in8[6] = 0;
        in8[7] = (uint32_t)(uintptr_t)trans_table;
        if ((err = XOS_SpriteOpB8(in8)) != nullptr)
            goto sprite_putchunk_restore;
    }

sprite_putchunk_restore:
    // FIXME: olds, in the global ws, should be in a union
    out[0] = olds[0];
    out[1] = olds[1];
    out[2] = olds[2];
    out[3] = olds[3];
    _kernel_oserror *restore_err = XOS_SpriteOpB4(out, in);
    if (err)
        return err;
    if (restore_err)
        return restore_err;

    uint32_t log2bpc;
    if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_Log2BPC, log2bpc)) != nullptr)
        return err;

    int32_t left_bits = left << (int32_t)log2bpc;
    int32_t width_bits = width_pixels << (int32_t)log2bpc;

    uint32_t log2bpp;
    if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_Log2BPP, log2bpp)) != nullptr)
        return err;

    *(uint32_t *)(ps_ws->globaltempws + spritelog2bpp) = log2bpp;
    uint32_t bits_per_pixel = 1u << log2bpp;
    uint32_t pixel_mask = bits_per_pixel >= 32u ? 0xFFFFFFFFu : ((1u << bits_per_pixel) - 1u);

    err = output_gsave(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
    err = sprite_translateby(left_bits, bottom, ps_ws);
    if (err) {
        return err;
    }

    uint32_t *colourbounds = ps_ws->colourbounds;
#if PSSprUseBBoxes
    uint32_t init = 0xFFFF0000u;
#else
    uint32_t init = 0x00FF0000u;
#endif
    for (int i = 0x100; i >= 0; --i) {
        colourbounds[i] = init;
    }

    const SpriteHeader *header = (const SpriteHeader *)(uintptr_t)sprite_addr;
    const uint8_t *image_base = (const uint8_t *)(uintptr_t)sprite_addr + header->image_offset;
    const uint8_t *mask_base = (const uint8_t *)(uintptr_t)sprite_addr + header->mask_offset;
    image_base += 63 * 32;
    mask_base += 63 * 32;

    uint32_t analysis_flags = (mask_flag ^ 8u) << 13;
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
                                    trans_table, pixel_mask, height_pixels,
                                core_job_ws, ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
    return output_grestore(ps_job_ws, ps_ws);
#endif

sprite_putchunk_fillandcols: {
        uint32_t *skip_entry = NULL;
#if PSSprFillChunk && PSSprUseBBoxes
        uint32_t best_area = 0u;
        uint32_t *best_ptr = NULL;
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
            if (best_ptr == NULL || area >= best_area) {
                best_area = area;
                best_ptr = &colourbounds[i];
            }
        }
        if (best_ptr != NULL) {
            err = sprite_fillboundingbox(colourbounds, best_ptr, trans_table, core_ws);
            if (err) {
                return err;
            }
            skip_entry = best_ptr;
        }
#else
        for (int i = 0x100; i >= 0; --i) {
            if ((colourbounds[i] & 0x00800000u) == 0u) {
                err = sprite_fillboundingbox(colourbounds, &colourbounds[i], trans_table, core_ws);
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
                                  analysis_flags, trans_table, core_ws);
            if (err) {
                return err;
            }
        }
        return output_grestore(ps_job_ws, ps_ws);
    }

sprite_putchunk_colourbycolour:
    for (int i = 0xFF; i >= 0; --i) {
        uint32_t *entry_ptr = &colourbounds[i];
        if ((*entry_ptr & 0x00800000u) != 0u) {
            continue;
        }
        err = sprite_putplane(image_base, mask_base, colourbounds,
                              entry_ptr, bits_per_pixel, pixel_mask,
                              analysis_flags, trans_table, core_ws);
        if (err) {
            return err;
        }
    }
    return output_grestore(ps_job_ws, ps_ws);
}

static _kernel_oserror *sprite_maskchunk(uint32_t reason,
                                        const OS_SpriteOp::Area* area,
                                         OS_SpriteOp::Id id,
                                        int32_t right_edge,
                                        int32_t top_edge,
                                        int32_t width_pixels,
                                        uint32_t sprite_mode,
                                        bool mask_exists,
                                        int32_t height_pixels,
                                        CoreGlobalWorkspace *core_ws)
{
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror* err;

    int32_t left = right_edge - width_pixels;
    int32_t bottom = top_edge - height_pixels;

    if (!mask_exists) {
        uint32_t log2bpc;
        if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_Log2BPC, log2bpc)) != nullptr)
            return err;

        int32_t left_bits = left << (int32_t)log2bpc;
        int32_t width_bits = width_pixels << (int32_t)log2bpc;

        uint32_t log2bpp;
        if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_Log2BPP, log2bpp)) != nullptr)
            return err;

        *(uint32_t *)(ps_ws->globaltempws + spritelog2bpp) = log2bpp;

        err = output_gsave(ps_job_ws, ps_ws);
        if (err) {
            return err;
        }
        err = sprite_translateby(left_bits, bottom, ps_ws);
        if (err) {
            return err;
        }

        int32_t width_pix = width_bits >> (int32_t)log2bpp;
        err = output_coordpair(width_pix, height_pixels, ps_ws);
        if (err) {
            return err;
        }
        err = output_immstring("SF ", ps_ws);
        if (err) {
            return err;
        }
        return output_grestore(ps_job_ws, ps_ws);
    }

    int32_t plot_x = -left - ps_job_ws->sourceclip_x;
    int32_t plot_y = -bottom - ps_job_ws->sourceclip_y;

    uint32_t xEigF, yEigF;
    if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_XEigFactor, xEigF)) != nullptr)
        return err;
    if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_YEigFactor, yEigF)) != nullptr)
        return err;

    plot_x <<= (int32_t)xEigF;
    plot_y <<= (int32_t)yEigF;

    uint32_t sprite_addr = *(uint32_t *)(ps_ws->globaltempws + spriteaddress);
    uint32_t r[4];
    r[0] = 0x200u + SpriteReason_SwitchOutputToMask;
    r[1] = (uint32_t)(uintptr_t)&ps_ws->sprarea;
    r[2] = sprite_addr;
    r[3] = 0;
    if ((err = XOS_SpriteOpB4(r, r)) != nullptr)
        return err;

    uint32_t *olds = (uint32_t *)(ps_ws->globaltempws + oldspritestate);
    olds[0] = r[0];
    olds[1] = r[1];
    olds[2] = r[2];
    olds[3] = r[3];

    if ((err = XOS_WriteI(16u)) != nullptr)
        goto sprite_maskchunk_restore;
    if ((err = XOS_WriteI(18u)) != nullptr)
        goto sprite_maskchunk_restore;
    if ((err = XOS_WriteI(4u)) != nullptr)
        goto sprite_maskchunk_restore;
    if ((err = XOS_WriteI(128u)) != nullptr)
        goto sprite_maskchunk_restore;

    uint32_t in[8];
    in[0] = (reason & ~0xFFu) | SpriteReason_PlotMaskScaled;
    in[1] = (uint32_t)(uintptr_t)area;
    in[2] = (reason & OS_SpriteOp::Flags_Ptr) != 0u
                ? (uint32_t)(uintptr_t)id.toHeader()
                : (uint32_t)(uintptr_t)id.toName();
    in[3] = (uint32_t)plot_x;
    in[4] = (uint32_t)plot_y;
    in[5] = 0;
    in[6] = 0;
    in[7] = 0;
    if ((err = XOS_SpriteOpB8(in)) != nullptr)
        goto sprite_maskchunk_restore;

sprite_maskchunk_restore:

    r[0] = olds[0];
    r[1] = olds[1];
    r[2] = olds[2];
    r[3] = olds[3];
    _kernel_oserror *restore_err = XOS_SpriteOpB4(r);
    if (err)
        return err;
    if (restore_err)
        return restore_err;

    uint32_t log2bpc;
    if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_Log2BPC, log2bpc)) != nullptr)
        return err;

    int32_t left_bits = left << (int32_t)log2bpc;
    int32_t width_bits = width_pixels << (int32_t)log2bpc;

    uint32_t log2bpp;
    if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_Log2BPP, log2bpp)) != nullptr)
        return err;

    *(uint32_t *)(ps_ws->globaltempws + spritelog2bpp) = log2bpp;
    uint32_t bits_per_pixel = 1u << log2bpp;
    uint32_t pixel_mask = bits_per_pixel >= 32u ? 0xFFFFFFFFu : ((1u << bits_per_pixel) - 1u);

    err = output_gsave(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
    err = sprite_translateby(left_bits, bottom, ps_ws);
    if (err) {
        return err;
    }

    const SpriteHeader *header = (const SpriteHeader *)(uintptr_t)sprite_addr;
    const uint8_t *mask_base = (const uint8_t *)(uintptr_t)sprite_addr + header->mask_offset;
    mask_base += 63 * 32;

#if PSSprUseBBoxes
    int32_t high_x = 0;
    int32_t high_y = 0;
    int32_t low_x = 0xFF;
    int32_t low_y = 0xFF;
    uint32_t transparent = 0;

    const uint8_t *row_mask = mask_base - (height_pixels - 1) * 32;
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
            mask_word = sprite_ror(mask_word, bits_per_pixel);
            x += (int32_t)bits_per_pixel;
        }
        row_mask += 32;
    }

    if (high_x < low_x) {
        return output_grestore(ps_job_ws, ps_ws);
    }

    int32_t box_left = low_x;
    int32_t box_right = high_x;
    int32_t box_bottom = low_y;
    int32_t box_top = high_y;
#else
    uint32_t transparent = 0;
    uint32_t opaque = 0;
    int32_t y = height_pixels - 1;
    const uint8_t *row_mask = mask_base - y * 32;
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
            mask_word = sprite_ror(mask_word, bits_per_pixel);
            x += (int32_t)bits_per_pixel;
        }
        row_mask += 32;
        y -= 1;
    }
    if (opaque == 0u) {
        return output_grestore(ps_job_ws, ps_ws);
    }
    int32_t box_left = 0;
    int32_t box_bottom = 0;
    int32_t box_right = width_bits - (int32_t)bits_per_pixel;
    int32_t box_top = height_pixels - 1;
#endif

    err = sprite_translateby(box_left, box_bottom, ps_ws);
    if (err) {
        return err;
    }

    const uint8_t *mask_row = mask_base - (box_bottom * 32);
    int32_t height = box_top - box_bottom + 1;
    int32_t width_pix = ((box_right - box_left) >> (int32_t)log2bpp) + 1;

    err = output_coordpair(width_pix, height, ps_ws);
    if (err) {
        return err;
    }

    if (transparent == 0u) {
        err = output_immstring("SF ", ps_ws);
        if (err) {
            return err;
        }
        return output_grestore(ps_job_ws, ps_ws);
    }

    err = output_immstring("S1\n", ps_ws);
    if (err) {
        return err;
    }

#if PSSprRLEncode
    if (ps_job_ws->joblevel2 != 0u) {
        err = ascii85_begin(ps_ws);
        if (err) {
            return err;
        }
    }
    ps_ws->globaltempws[sprstringlen] = 0;
    *(uint32_t *)(ps_ws->globaltempws + sprrepeatcount) = 0;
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
                err = sprite_putmaskbyte(&outbits, ps_job_ws, ps_ws);
                if (err) {
                    return err;
                }
            }

            x += (int32_t)bits_per_pixel;
            mask_word >>= bits_per_pixel;
        }

        while (1) {
            uint32_t carry = outbits & 0x80000000u;
            outbits <<= 1;
            if (carry != 0u) {
                err = sprite_putmaskbyte(&outbits, ps_job_ws, ps_ws);
                if (err) {
                    return err;
                }
                break;
            }
        }

#if !PSSprRLEncode
        err = output_character('\n', ps_ws);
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
    err = sprite_endoutput(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
#endif
    return output_grestore(ps_job_ws, ps_ws);
}

_kernel_oserror *sprite_commonoutput(OS_SpriteOp::Flags flags,
                                    const OS_SpriteOp::Area* area,
                                         OS_SpriteOp::Id id,
                                    int32_t width_pixels,
                                    int32_t height_pixels,
                                    uint32_t sprite_mode,
                                    const void *trans_table,
                                    uint32_t mask_flag,
                                    uint32_t log2bpc,
                                    CoreGlobalWorkspace *core_ws)
{
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = sprite_createtempsprite(sprite_mode, log2bpc, ps_ws);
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
            err = sprite_putchunk((uint32_t)flags, area, id,
                                  remaining_width, height, width, sprite_mode,
                                  trans_table, mask_flag, chunk_height,
                                  core_ws);
            if (err) {
                return err;
            }
            height -= chunk_height;
        }
        remaining_width -= width;
    }

    return NULL;
}

_kernel_oserror *sprite_mask_commonoutput(OS_SpriteOp::Flags flags,
                                         const OS_SpriteOp::Area* area,
                                         OS_SpriteOp::Id id,
                                         int32_t width_pixels,
                                         int32_t height_pixels,
                                         uint32_t sprite_mode,
                                         bool maskExists,
                                         uint32_t log2bpc,
                                         CoreGlobalWorkspace *core_ws)
{
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = sprite_createtempsprite(sprite_mode, log2bpc, ps_ws);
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
            err = sprite_maskchunk((uint32_t)flags, area, id,
                                   remaining_width, height, width, sprite_mode,
                                   maskExists, chunk_height,
                                   core_ws);
            if (err) {
                return err;
            }
            height -= chunk_height;
        }
        remaining_width -= width;
    }

    return nullptr;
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
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    const void *table = trans_table;
    _kernel_oserror *err = NULL;
    uint32_t action = 0;
    const int32_t *scale_factors = NULL;
    uint32_t log2bpc = 0;
    OS_SpriteOp::Flags flags = (OS_SpriteOp::Flags)(reason & (0x100u | 0x200u));
    const OS_SpriteOp::Area *area = (const OS_SpriteOp::Area *)sprite_area;
    OS_SpriteOp::Id id((const char *)sprite_name_or_ptr);
    if ((flags & OS_SpriteOp::Flags_Ptr) != 0u) {
        id = OS_SpriteOp::Id((const OS_SpriteOp::Header *)sprite_name_or_ptr);
    }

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

    action = gcol_action & 0xFu;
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
    {
        uint32_t log2bpp;
        if ((err = XOS_ReadModeVariable(spriteMode, VduExt_Log2BPP, log2bpp)) != nullptr)
            goto sprite_put_cleanup;

        if (log2bpp == 4u || log2bpp == 5u) {
            if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) != 0u) {
                err = sprite_scaling(spriteMode, scale_factors, core_job_ws, ps_ws, NULL);
                if (err) {
                    goto sprite_put_cleanup;
                }
                if (log2bpp == 5u) {
                    err = sprite_output32bpp(flags, area, id,
                                             spriteWidth, spriteHeight, action, ps_job_ws, ps_ws);
                } else {
                    err = sprite_output16bpp(flags, area, id,
                                             spriteWidth, spriteHeight, action, ps_job_ws, ps_ws);
                }
                {
                    _kernel_oserror *grestore_err = output_grestore(ps_job_ws, ps_ws);
                    if (!err) {
                        err = grestore_err;
                    }
                }
                goto sprite_put_cleanup;
            }

            if ((err = sprite_make32Ktable(spriteMode, ps_ws, &table)) != nullptr)
                goto sprite_put_cleanup;

            spriteMode = medusa_same_dpi_g256_mode(spriteMode);
        }
    }
#endif

    err = sprite_scaling(spriteMode, scale_factors, core_job_ws, ps_ws, &log2bpc);
    if (err) {
        goto sprite_put_cleanup;
    }

    err = sprite_commonoutput(flags, area, id,
                              spriteWidth, spriteHeight, spriteMode,
                              table, action, log2bpc,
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
                            CoreGlobalWorkspace *core_ws)
{
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    (void)gcol_action;
    (void)trans_table;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;
    uint32_t spriteWidth;
    uint32_t spriteHeight;
    bool maskExists;
    uint32_t spriteMode;
    uint32_t log2bpc = 0;
    OS_SpriteOp::Flags flags = (OS_SpriteOp::Flags)(reason & (0x100u | 0x200u));
    const OS_SpriteOp::Area *area = (const OS_SpriteOp::Area *)sprite_area;
    OS_SpriteOp::Id id((const char *)sprite_name_or_ptr);
    if ((flags & OS_SpriteOp::Flags_Ptr) != 0u) {
        id = OS_SpriteOp::Id((const OS_SpriteOp::Header *)sprite_name_or_ptr);
    }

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
    maskExists = r[5] == 1;
    spriteMode = r[6];
        
    if (spriteWidth == 0u || spriteHeight == 0u) {
        err = output_grestore(ps_job_ws, ps_ws);
        goto sprite_mask_cleanup;
    }

    if ((err = sprite_scaling(spriteMode, scale, core_job_ws, ps_ws, &log2bpc)) != nullptr)
        goto sprite_mask_cleanup;

    err = sprite_mask_commonoutput(flags, area, id,
                                   spriteWidth, spriteHeight, spriteMode,
                                   maskExists, log2bpc,
                                   core_ws);
    if (err) {
        goto sprite_mask_cleanup;
    }

    err = output_grestore(ps_job_ws, ps_ws);

sprite_mask_cleanup:
    core_ws->passthrough = old_passthrough;
    return err;
}
