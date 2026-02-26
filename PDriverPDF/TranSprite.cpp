#include "PDriverPDF/Sprite.h"

#include <stddef.h>

#include "Core/Constants.h"
#include "Core/Sprite.h"
#include "Core/OS.h"
#include "PDriverPDF/GlobalWS.h"
#include "PDriverPDF/JobWS.h"
#include "PDriverPDF/PDriverPDF.h"
#include "PDriverPDF/Private.h"

static _kernel_oserror *transsprite_output_realspace(int32_t numerator,
                                                    int32_t denominator,
                                                PDriverPDFGlobalWorkspace *ps_ws)
{
    _kernel_oserror *err = output_real(numerator, denominator, ps_ws);
    if (err)
        return err;

    return output_character(' ', ps_ws);
}

static _kernel_oserror *transsprite_output_fixed16_16_space(int32_t value,
                                                           PDriverPDFGlobalWorkspace *ps_ws) {
    return transsprite_output_realspace(value, 65536, ps_ws);
}

static _kernel_oserror *transsprite_output_fixed24_8_space(int32_t value,
                                                        PDriverPDFGlobalWorkspace *ps_ws) {
    return transsprite_output_realspace(value, 256, ps_ws);
}

static _kernel_oserror *transsprite_output_integer_cm(int32_t a,
                                                     int32_t b,
                                                     int32_t c,
                                                     int32_t d,
                                                     int32_t e,
                                                     int32_t f,
                                                    PDriverPDFGlobalWorkspace *ps_ws)
{
    _kernel_oserror *err = output_numberspace(a, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(b, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(c, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(d, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(e, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(f, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("cm\n", ps_ws);
}

static _kernel_oserror *transsprite_checkR5bit4(uint32_t reason,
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

static _kernel_oserror *transsprite_plot(uint32_t reason,
                                        const void *sprite_area,
                                        const void *sprite_name_or_ptr,
                                        uint32_t flags,
                                        const int32_t *source_rect,
                                        uint32_t gcol_action,
                                        const int32_t *matrix_or_coords,
                                        const void *trans_table,
                                        CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    const void *table = trans_table;
    _kernel_oserror *err;
    int32_t srcwidth = 0;
    int32_t srcheight = 0;
    int gsave_active = 0;
    uint32_t reason_low = 0;
    int is_mask = 0;
    int is_parallelogram = 0;
    uint32_t action = 0;
    uint32_t mask_exists = 0;
    uint32_t sprite_mode = 0;

    if (table == (const void *)-1) {
        table = NULL;
    }

#if Medusa
    sprite_clear32Ktable(ps_ws);
#endif

    uint8_t old_passthrough = core_ws->passthrough;
    ps_ws->globaltempws[sprpassthrough] = old_passthrough;
    core_ws->passthrough = (uint8_t)(old_passthrough | passthrough_spr);

    uint32_t r[8];
    r[0] = (reason & ~0xFFu) | SpriteReason_ReadSpriteSize;
    r[1] = (uint32_t)(uintptr_t)sprite_area;
    r[2] = (uint32_t)(uintptr_t)sprite_name_or_ptr;
    if ((err = XOS_SpriteOpB8(r, r)) != nullptr)
        goto transsprite_cleanup;

    srcwidth = (int32_t)r[3];
    srcheight = (int32_t)r[4];

    if ((flags & 2u) != 0u) {
        int32_t srcx0 = source_rect[0];
        int32_t srcy0 = source_rect[1];
        int32_t srcx1 = source_rect[2];
        int32_t srcy1 = source_rect[3];

        if (srcx0 < 0) {
            srcx0 = 0;
        }
        if (srcx0 >= srcwidth) {
            srcx0 = srcwidth - 1;
        }
        if (srcy0 < 0) {
            srcy0 = 0;
        }
        if (srcy0 >= srcheight) {
            srcy0 = srcheight - 1;
        }
        if (srcx1 < -1) {
            srcx1 = -1;
        }
        if (srcx1 > srcwidth) {
            srcx1 = srcwidth;
        }
        if (srcy1 < -1) {
            srcy1 = -1;
        }
        if (srcy1 > srcheight) {
            srcy1 = srcheight;
        }

        srcwidth = srcx1 - srcx0;
        if (srcwidth < 0) {
            srcx0 = srcx1 + 1;
        }
        srcheight = srcy1 - srcy0;
        if (srcheight < 0) {
            srcy0 = srcy1 + 1;
        }

        ps_job_ws->sourceclip_x = srcx0;
        ps_job_ws->sourceclip_y = srcy0;
    } else {
        srcheight = -srcheight;
        ps_job_ws->sourceclip_x = 0;
        ps_job_ws->sourceclip_y = 0;
    }

    if (srcwidth < 0) {
        srcwidth = -srcwidth;
    }
    if (srcheight < 0) {
        srcheight = -srcheight;
    }

#if PSCoordSpeedUps
    err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        goto transsprite_cleanup;
    }
#endif
    err = output_gsave(ps_job_ws, ps_ws);
    if (err) {
        goto transsprite_cleanup;
    }
    gsave_active = 1;

    if (srcwidth == 0 || srcheight == 0) {
        err = output_grestore(ps_job_ws, ps_ws);
        gsave_active = 0;
        goto transsprite_cleanup;
    }

    reason_low = reason & 0xFFu;
    is_mask = (reason_low == SpriteReason_PlotMaskTransformed);
    is_parallelogram = (flags & 1u) != 0u;
    action = gcol_action & 0xFu;

    if (!is_mask) {
        err = transsprite_checkR5bit4(reason, sprite_area, sprite_name_or_ptr,
                                      gcol_action, &table);
        if (err) {
            goto transsprite_cleanup;
        }
    }

    r[0] = (reason & ~0xFFu) | SpriteReason_ReadSpriteSize;
    r[1] = (uint32_t)(uintptr_t)sprite_area;
    r[2] = (uint32_t)(uintptr_t)sprite_name_or_ptr;
    if ((err = XOS_SpriteOpB8(r, r)) != nullptr)
        goto transsprite_cleanup;

    mask_exists = r[5];
    sprite_mode = r[6];

    if (!is_mask) {
        if (mask_exists == 0u) {
            action &= 7u;
        }
        if ((action & 7u) != 0u) {
            err = output_grestore(ps_job_ws, ps_ws);
            gsave_active = 0;
            goto transsprite_cleanup;
        }
    }

#if Medusa
    if (!is_mask) {
        uint32_t log2bpp;
        if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_Log2BPP, log2bpp)) != nullptr)
            goto transsprite_cleanup;
        
        if ((log2bpp == 4u || log2bpp == 5u) && (core_job_ws->info_features & 1u) == 0u) {
            err = sprite_make32Ktable(sprite_mode, ps_ws, &table);
            if (err) {
                goto transsprite_cleanup;
            }
            sprite_mode = medusa_same_dpi_g256_mode(sprite_mode);
        }
    }
#endif

    if (is_parallelogram) {
        const int32_t *p = matrix_or_coords;
        int32_t x0 = p[0];
        int32_t y0 = p[1];
        int32_t x1 = p[2];
        int32_t y1 = p[3];
        int32_t x3 = p[6];
        int32_t y3 = p[7];

        int32_t a = x1 - x0;
        int32_t b = y1 - y0;
        int32_t c = x3 - x0;
        int32_t d = y3 - y0;
        int32_t e = x0;
        int32_t f = y0;

        err = transsprite_output_fixed24_8_space(a, ps_ws);
        if (err) {
            goto transsprite_cleanup;
        }
        err = transsprite_output_fixed24_8_space(b, ps_ws);
        if (err) {
            goto transsprite_cleanup;
        }
        err = transsprite_output_fixed24_8_space(c, ps_ws);
        if (err) {
            goto transsprite_cleanup;
        }
        err = transsprite_output_fixed24_8_space(d, ps_ws);
        if (err) {
            goto transsprite_cleanup;
        }
        err = transsprite_output_fixed24_8_space(e, ps_ws);
        if (err) {
            goto transsprite_cleanup;
        }
        err = transsprite_output_fixed24_8_space(f, ps_ws);
        if (err) {
            goto transsprite_cleanup;
        }
        err = output_immstring("cm\n", ps_ws);
        if (err) {
            goto transsprite_cleanup;
        }
    } else {
        const int32_t *p = matrix_or_coords;

        err = transsprite_output_fixed16_16_space(p[0], ps_ws);
        if (err) {
            goto transsprite_cleanup;
        }
        err = transsprite_output_fixed16_16_space(p[1], ps_ws);
        if (err) {
            goto transsprite_cleanup;
        }
        err = transsprite_output_fixed16_16_space(p[2], ps_ws);
        if (err) {
            goto transsprite_cleanup;
        }
        err = transsprite_output_fixed16_16_space(p[3], ps_ws);
        if (err) {
            goto transsprite_cleanup;
        }
        err = transsprite_output_fixed24_8_space(p[4], ps_ws);
        if (err) {
            goto transsprite_cleanup;
        }
        err = transsprite_output_fixed24_8_space(p[5], ps_ws);
        if (err) {
            goto transsprite_cleanup;
        }
        err = output_immstring("cm\n", ps_ws);
        if (err) {
            goto transsprite_cleanup;
        }

        uint32_t xeigF, yeigF;
        if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_XEigFactor, xeigF)) != nullptr)
            goto transsprite_cleanup;
        if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_YEigFactor, yeigF)) != nullptr)
            goto transsprite_cleanup;

        int32_t x_eig = (int32_t)(1u << xeigF);
        int32_t y_eig = (int32_t)(1u << yeigF);

        err = transsprite_output_integer_cm(x_eig, 0, 0, y_eig, 0, 0, ps_ws);
        if (err) {
            goto transsprite_cleanup;
        }

        if (ps_job_ws->sourceclip_x != 0 || ps_job_ws->sourceclip_y != 0) {
            err = transsprite_output_integer_cm(1, 0, 0, 1,
                                                ps_job_ws->sourceclip_x,
                                                ps_job_ws->sourceclip_y, ps_ws);
            if (err) {
                goto transsprite_cleanup;
            }
        }

        err = transsprite_output_integer_cm(srcwidth, 0, 0, srcheight, 0, 0, ps_ws);
        if (err) {
            goto transsprite_cleanup;
        }
    }

    if (is_mask) {
        err = sprite_mask_commonoutput(reason, sprite_area, sprite_name_or_ptr,
                                       srcwidth, srcheight, sprite_mode,
                                       mask_exists, 0,
                                       core_ws);
    } else {
        err = sprite_commonoutput(reason, sprite_area, sprite_name_or_ptr,
                                  srcwidth, srcheight, sprite_mode,
                                  table, action, 0,
                                  core_ws);
    }
    if (err) {
        goto transsprite_cleanup;
    }

    err = output_grestore(ps_job_ws, ps_ws);
    gsave_active = 0;

transsprite_cleanup:
    if (gsave_active) {
        _kernel_oserror *grestore_err = output_grestore(ps_job_ws, ps_ws);
        if (!err) {
            err = grestore_err;
        }
    }
#if Medusa
    (void)sprite_free32Ktable(ps_ws);
#endif
    core_ws->passthrough = old_passthrough;
    return err;
}

_kernel_oserror *sprite_plotmasktransformed(uint32_t reason,
                                           const void *sprite_area,
                                           const void *sprite_name_or_ptr,
                                           uint32_t flags,
                                           const int32_t *source_rect,
                                           uint32_t gcol_action,
                                           const int32_t *matrix_or_coords,
                                           const void *trans_table,
                                           CoreGlobalWorkspace *core_ws) {
    return transsprite_plot(reason, sprite_area, sprite_name_or_ptr, flags,
                            source_rect, gcol_action, matrix_or_coords,
                            trans_table, core_ws);
}

_kernel_oserror *sprite_plotspritetransformed(uint32_t reason,
                                             const void *sprite_area,
                                             const void *sprite_name_or_ptr,
                                             uint32_t flags,
                                             const int32_t *source_rect,
                                             uint32_t gcol_action,
                                             const int32_t *matrix_or_coords,
                                             const void *trans_table,
                                             CoreGlobalWorkspace *core_ws) {
    return transsprite_plot(reason, sprite_area, sprite_name_or_ptr, flags,
                            source_rect, gcol_action, matrix_or_coords,
                            trans_table, core_ws);
}
