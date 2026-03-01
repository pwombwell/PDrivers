#include "PDriverPS/Sprite.h"

#include <stddef.h>

#include "Core/Constants.h"
#include "Core/Sprite.h"
#include "Core/OS.h"
#include "PDriverPS/GlobalWS.h"
#include "PDriverPS/JobWS.h"
#include "PDriverPS/PDriverPS.h"
#include "PDriverPS/Private.h"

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

static _kernel_oserror *transsprite_output_parallelogram_scaling(uint32_t sprite_mode,
                                                                uint32_t *log2bpc_out,
                                                                PDriverPSGlobalWorkspace *ps_ws)
{
    _kernel_oserror* err;

    uint32_t log2bpp;
    if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_Log2BPP, log2bpp)) != nullptr)
        return err;

    uint32_t bits_per_pixel = 1u << log2bpp;

    if ((err = output_numberspace(1, ps_ws)) != nullptr)
        return err;
    if ((err = output_numberspace((int32_t)bits_per_pixel, ps_ws)) != nullptr)
        return err;
    if ((err = output_numberspace(1, ps_ws)) != nullptr)
        return err;
    if ((err = output_numberspace(1, ps_ws)) != nullptr)
        return err;
    if ((err = output_immstring("SS\n", ps_ws)) != nullptr)
        return err;
    if ((err = output_numberspace((int32_t)bits_per_pixel, ps_ws)) != nullptr)
        return err;
    if ((err = output_immstring("SM\n", ps_ws)) != nullptr)
        return err;

    uint32_t log2bpc;
    if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_Log2BPC, log2bpc)) != nullptr)
        return err;

    if (log2bpc_out)
        *log2bpc_out = log2bpc;

    return nullptr;
}

static _kernel_oserror *transsprite_outputscaling(uint32_t sprite_mode,
                                                uint32_t *log2bpc_out,
                                                 PDriverPSJobWorkspace *ps_job_ws,
                                                 PDriverPSGlobalWorkspace *ps_ws)
{
    _kernel_oserror* err;

    uint32_t xeigF, yeigF;
    if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_XEigFactor, xeigF)) != nullptr)
        return err;
    if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_YEigFactor, yeigF)) != nullptr)
        return err;

    uint32_t x_eig = 1u << xeigF;
    uint32_t y_eig = 1u << yeigF;

    uint32_t log2bpp;
    if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_Log2BPP, log2bpp)) != nullptr)
        return err;

    uint32_t bits_per_pixel = 1u << log2bpp;

    if ((err = output_numberspace((int32_t)x_eig, ps_ws)) != nullptr)
        return err;
    if ((err = output_numberspace((int32_t)bits_per_pixel, ps_ws)) != nullptr)
        return err;
    if ((err = output_numberspace((int32_t)y_eig, ps_ws)) != nullptr)
        return err;
    if ((err = output_numberspace(1, ps_ws)) != nullptr)
        return err;
    if ((err = output_immstring("SS\n", ps_ws)) != nullptr)
        return err;
    if ((err = output_numberspace((int32_t)bits_per_pixel, ps_ws)) != nullptr)
        return err;
    if ((err = output_immstring("SM\n", ps_ws)) != nullptr)
        return err;

    uint32_t log2bpc;
    if ((err = XOS_ReadModeVariable(sprite_mode, VduExt_Log2BPC, log2bpc)) != nullptr)
        return err;

    if (log2bpc_out)
        *log2bpc_out = log2bpc;

    if (ps_job_ws->sourceclip_x != 0 || ps_job_ws->sourceclip_y != 0) {
        if ((err = output_numberspace(ps_job_ws->sourceclip_x, ps_ws)) != nullptr)
            return err;
        if ((err = output_numberspace((int32_t)bits_per_pixel, ps_ws)) != nullptr)
            return err;
        if ((err = output_immstring("mul ", ps_ws)) != nullptr)
            return err;
        if ((err = output_numberspace(ps_job_ws->sourceclip_y, ps_ws)) != nullptr)
            return err;
        if ((err = output_immstring("T\n", ps_ws)) != nullptr)
            return err;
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
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    const void *table = trans_table;
    _kernel_oserror *err = NULL;
    uint8_t old_passthrough = 0;
    int32_t srcwidth = 0;
    int32_t srcheight = 0;
    int gsave_active = 0;
    uint32_t reason_low = 0;
    int is_mask = 0;
    int is_parallelogram = 0;
    uint32_t action = 0;
    bool mask_exists;
    uint32_t sprite_mode = 0;
    uint32_t log2bpc = 0;
    OS_SpriteOp::Flags areaFlags = (OS_SpriteOp::Flags)(reason & (0x100u | 0x200u));
    const OS_SpriteOp::Area *spriteArea = (const OS_SpriteOp::Area *)sprite_area;
    OS_SpriteOp::Id spriteId((const char *)sprite_name_or_ptr);
    if ((areaFlags & OS_SpriteOp::Flags_Ptr) != 0u) {
        spriteId = OS_SpriteOp::Id((const OS_SpriteOp::Header *)sprite_name_or_ptr);
    }

    if (table == (const void *)-1) {
        table = NULL;
    }

#if Medusa
    sprite_clear32Ktable(ps_ws);
#endif

    old_passthrough = core_ws->passthrough;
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

#if PSCoordSpeedUps
    err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        goto transsprite_cleanup;
    }
#endif
    gsave_active = 0;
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
    if (is_parallelogram) {
        for (int i = 0; i < 8; ++i) {
            if ((err = output_numberspace(matrix_or_coords[i], ps_ws)) != nullptr)
                goto transsprite_cleanup;
        }
        if ((err = output_numberspace(srcwidth, ps_ws)) != nullptr)
            goto transsprite_cleanup;
        if ((err = output_numberspace(srcheight, ps_ws)) != nullptr)
            goto transsprite_cleanup;
        if ((err = output_immstring("PAR\n", ps_ws)) != nullptr)
            goto transsprite_cleanup;

        if (srcwidth < 0) {
            srcwidth = -srcwidth;
        }
        if (srcheight < 0) {
            srcheight = -srcheight;
        }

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

        mask_exists = r[5] == 1;
        sprite_mode = r[6];

        if (!is_mask) {
            if (!mask_exists) {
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

            if (log2bpp == 4u || log2bpp == 5u) {
                if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) != 0u) {
                    if (log2bpp == 5u) {
                        err = output_immstring("1 32 1 1 SS  32 SM\n", ps_ws);
                        if (!err) {
                            err = sprite_output32bpp(areaFlags, spriteArea, spriteId,
                                                     (uint32_t)srcwidth, (uint32_t)srcheight,
                                                     action, ps_job_ws, ps_ws);
                        }
                    } else {
                        err = output_immstring("1 16 1 1 SS  16 SM\n", ps_ws);
                        if (!err) {
                            err = sprite_output16bpp(areaFlags, spriteArea, spriteId,
                                                     (uint32_t)srcwidth, (uint32_t)srcheight,
                                                     action, ps_job_ws, ps_ws);
                        }
                    }
                    {
                        _kernel_oserror *grestore_err = output_grestore(ps_job_ws, ps_ws);
                        gsave_active = 0;
                        if (!err) {
                            err = grestore_err;
                        }
                    }
                    goto transsprite_cleanup;
                }

                err = sprite_make32Ktable(sprite_mode, ps_ws, &table);
                if (err) {
                    goto transsprite_cleanup;
                }
                sprite_mode = medusa_same_dpi_g256_mode(sprite_mode);
            }
        }
#endif

        log2bpc = 0;
        err = transsprite_output_parallelogram_scaling(sprite_mode, &log2bpc, ps_ws);
        if (err) {
            goto transsprite_cleanup;
        }

        if (is_mask) {
            err = sprite_mask_commonoutput(areaFlags, spriteArea, spriteId,
                                           srcwidth, srcheight, sprite_mode,
                                           mask_exists, log2bpc,
                                           core_ws);
        } else {
            err = sprite_commonoutput(areaFlags, spriteArea, spriteId,
                                      srcwidth, srcheight, sprite_mode,
                                      table, action, log2bpc,
                                      core_ws);
        }
        if (err) {
            goto transsprite_cleanup;
        }

        err = output_grestore(ps_job_ws, ps_ws);
        gsave_active = 0;
        goto transsprite_cleanup;
    }

    for (int i = 0; i < 6; ++i) {
        err = output_numberspace(matrix_or_coords[i], ps_ws);
        if (err) {
            goto transsprite_cleanup;
        }
    }
    err = output_immstring("SDM\n", ps_ws);
    if (err) {
        goto transsprite_cleanup;
    }

    if (srcwidth < 0) {
        srcwidth = -srcwidth;
    }
    if (srcheight < 0) {
        srcheight = -srcheight;
    }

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

    mask_exists = r[5] == 1;
    sprite_mode = r[6];

    if (!is_mask) {
        if (!mask_exists) {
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

        if (log2bpp == 4u || log2bpp == 5u) {
            if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) != 0u) {
                uint32_t log2bpc = 0;
                err = transsprite_outputscaling(sprite_mode, &log2bpc, ps_job_ws, ps_ws);
                if (err) {
                    goto transsprite_cleanup;
                }
                if (log2bpp == 5u) {
                    err = sprite_output32bpp(areaFlags, spriteArea, spriteId,
                                             (uint32_t)srcwidth, (uint32_t)srcheight,
                                             action, ps_job_ws, ps_ws);
                } else {
                    err = sprite_output16bpp(areaFlags, spriteArea, spriteId,
                                             (uint32_t)srcwidth, (uint32_t)srcheight,
                                             action, ps_job_ws, ps_ws);
                }
                {
                    _kernel_oserror *grestore_err = output_grestore(ps_job_ws, ps_ws);
                    gsave_active = 0;
                    if (!err) {
                        err = grestore_err;
                    }
                }
                goto transsprite_cleanup;
            }

            err = sprite_make32Ktable(sprite_mode, ps_ws, &table);
            if (err) {
                goto transsprite_cleanup;
            }
            sprite_mode = medusa_same_dpi_g256_mode(sprite_mode);
        }
    }
#endif

    log2bpc = 0;
    err = transsprite_outputscaling(sprite_mode, &log2bpc, ps_job_ws, ps_ws);
    if (err) {
        goto transsprite_cleanup;
    }

    if (is_mask) {
        err = sprite_mask_commonoutput(areaFlags, spriteArea, spriteId,
                                       srcwidth, srcheight, sprite_mode,
                                       mask_exists, log2bpc,
                                       core_ws);
    } else {
        err = sprite_commonoutput(areaFlags, spriteArea, spriteId,
                                  srcwidth, srcheight, sprite_mode,
                                  table, action, log2bpc,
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
