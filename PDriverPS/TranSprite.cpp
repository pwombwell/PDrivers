#include "Core/PDriver.h"

#include "GlobalWS.h"
#include "JobWS.h"
#include "PDriverPS.h"
#include "Private.h"
#include "Sprite.h"

#include "Core/Constants.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Sprite.h"
#include "Core/Workspace.h"
#include "PDriverV/Sprite.h"

#include "RLib/Geometry.h"

#include <stddef.h>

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
                                        const Sprite::Selector& sprite,
                                        uint32_t flags,
                                        const IntRect *sourceRect,
                                        uint32_t gcol_action,
                                        const int32_t *matrix_or_coords,
                                        const ColourTransBlock *table,
                                        CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;
    uint8_t old_passthrough = 0;
    int gsave_active = 0;
    const Sprite::Palette* palette = nullptr;
    int32_t srcWidth = 0;
    int32_t srcHeight = 0;
    uint32_t sprite_mode = 0;

    if ((flags & (1u << 1)) == 0)
        sourceRect = nullptr;

    bool is_mask = (reason & 0xffu) == SpriteReason_PlotMaskTransformed;
    bool is_parallelogram = (flags & 1u) != 0u;
    uint32_t action = gcol_action & 0xFu;
    uint32_t log2bpc = 0;

    if (table == (const ColourTransBlock*)-1)
        table = nullptr;

    old_passthrough = core_ws->passthrough;
    ps_ws->globaltempws.spritePlotting.sprpassthrough = old_passthrough;
    core_ws->passthrough = (uint8_t)(old_passthrough | passthrough_spr);

    Sprite::Info spriteInfo;
    if ((err = spriteInfo.get(sprite)) != nullptr)
        goto transsprite_cleanup;

    srcWidth = (int32_t)spriteInfo.width();
    srcHeight = (int32_t)spriteInfo.height();

    if (sourceRect) {
        int32_t srcx0 = sourceRect->x0;
        int32_t srcy0 = sourceRect->y0;
        int32_t srcx1 = sourceRect->x1;
        int32_t srcy1 = sourceRect->y1;

        if (srcx0 < 0) srcx0 = 0;
        if (srcx0 >= srcWidth) srcx0 = srcWidth - 1;
        if (srcy0 < 0) srcy0 = 0;
        if (srcy0 >= srcHeight) srcy0 = srcHeight - 1;
        if (srcx1 < -1) srcx1 = -1;
        if (srcx1 > srcWidth) srcx1 = srcWidth;
        if (srcy1 < -1) srcy1 = -1;
        if (srcy1 > srcHeight) srcy1 = srcHeight;

        srcWidth = srcx1 - srcx0;
        if (srcWidth < 0) srcx0 = srcx1 + 1;
        srcHeight = srcy1 - srcy0;
        if (srcHeight < 0) srcy0 = srcy1 + 1;

        ps_job_ws->sourceclip_x = srcx0;
        ps_job_ws->sourceclip_y = srcy0;
    } else {
        srcHeight = -srcHeight;
        ps_job_ws->sourceclip_x = 0;
        ps_job_ws->sourceclip_y = 0;
    }

#if PSCoordSpeedUps
    if ((err = ensure_OScoords(ps_job_ws, ps_ws)) != nullptr)
        goto transsprite_cleanup;
#endif
    if ((err = output_gsave(ps_job_ws, ps_ws)) != nullptr)
        goto transsprite_cleanup;
    gsave_active = 1;

    if (srcWidth == 0 || srcHeight == 0) {
        err = output_grestore(ps_job_ws, ps_ws);
        gsave_active = 0;
        goto transsprite_cleanup;
    }

    sprite_mode = spriteInfo.mode().toNumber();

    if (is_parallelogram) {
        for (int i = 0; i < 8; ++i) {
            if ((err = output_numberspace(matrix_or_coords[i], ps_ws)) != nullptr)
                goto transsprite_cleanup;
        }
        if ((err = output_numberspace(srcWidth, ps_ws)) != nullptr)
            goto transsprite_cleanup;
        if ((err = output_numberspace(srcHeight, ps_ws)) != nullptr)
            goto transsprite_cleanup;
        if ((err = output_immstring("PAR\n", ps_ws)) != nullptr)
            goto transsprite_cleanup;

        if (!is_mask) {
            if ((err = sprite_checkR5bit4(sprite, gcol_action, palette)) != nullptr)
                goto transsprite_cleanup;
            if (!spriteInfo.hasMask())
                action &= 7u;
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
                        if (!err)
                            err = sprite_output32bpp(sprite, spriteInfo, action, ps_job_ws, ps_ws);
                    } else {
                        err = output_immstring("1 16 1 1 SS  16 SM\n", ps_ws);
                        if (!err)
                            err = sprite_output16bpp(sprite, spriteInfo, action, ps_job_ws, ps_ws);
                    }
                    {
                        _kernel_oserror *grestore_err = output_grestore(ps_job_ws, ps_ws);
                        gsave_active = 0;
                        if (!err) err = grestore_err;
                    }
                    goto transsprite_cleanup;
                }

                if ((err = sprite_make32Ktable(OS::Mode(sprite_mode), table, ps_ws)) != nullptr)
                    goto transsprite_cleanup;
                sprite_mode = medusa_same_dpi_g256_mode(sprite_mode);
                spriteInfo.setMode(OS::Mode(sprite_mode));
            }
        }
#endif

        if ((err = transsprite_output_parallelogram_scaling(sprite_mode, &log2bpc, ps_ws)) != nullptr)
            goto transsprite_cleanup;

        if (is_mask) {
            err = sprite_mask_commonoutput(sprite, spriteInfo, srcWidth, srcHeight, log2bpc, core_ws);
        } else {
            err = sprite_commonoutput(sprite, spriteInfo, srcWidth, srcHeight,
                                      table, palette, action, log2bpc, core_ws);
        }
        if (err)
            goto transsprite_cleanup;

        err = output_grestore(ps_job_ws, ps_ws);
        gsave_active = 0;
        goto transsprite_cleanup;
    }

    for (int i = 0; i < 6; ++i) {
        if ((err = output_numberspace(matrix_or_coords[i], ps_ws)) != nullptr)
            goto transsprite_cleanup;
    }
    if ((err = output_immstring("SDM\n", ps_ws)) != nullptr)
        goto transsprite_cleanup;

    if (srcWidth < 0) srcWidth = -srcWidth;
    if (srcHeight < 0) srcHeight = -srcHeight;

    if (!is_mask) {
        if ((err = sprite_checkR5bit4(sprite, gcol_action, palette)) != nullptr)
            goto transsprite_cleanup;
        if (!spriteInfo.hasMask())
            action &= 7u;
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
                uint32_t tmpLog2bpc = 0;
                if ((err = transsprite_outputscaling(sprite_mode, &tmpLog2bpc, ps_job_ws, ps_ws)) != nullptr)
                    goto transsprite_cleanup;
                if (log2bpp == 5u) {
                    err = sprite_output32bpp(sprite, spriteInfo, action, ps_job_ws, ps_ws);
                } else {
                    err = sprite_output16bpp(sprite, spriteInfo, action, ps_job_ws, ps_ws);
                }
                {
                    _kernel_oserror *grestore_err = output_grestore(ps_job_ws, ps_ws);
                    gsave_active = 0;
                    if (!err) err = grestore_err;
                }
                goto transsprite_cleanup;
            }

            if ((err = sprite_make32Ktable(OS::Mode(sprite_mode), table, ps_ws)) != nullptr)
                goto transsprite_cleanup;
            sprite_mode = medusa_same_dpi_g256_mode(sprite_mode);
            spriteInfo.setMode(OS::Mode(sprite_mode));
        }
    }
#endif

    if ((err = transsprite_outputscaling(sprite_mode, &log2bpc, ps_job_ws, ps_ws)) != nullptr)
        goto transsprite_cleanup;

    if (is_mask) {
        err = sprite_mask_commonoutput(sprite, spriteInfo, srcWidth, srcHeight, log2bpc, core_ws);
    } else {
        err = sprite_commonoutput(sprite, spriteInfo, srcWidth, srcHeight,
                                  table, palette, action, log2bpc, core_ws);
    }
    if (err)
        goto transsprite_cleanup;

    err = output_grestore(ps_job_ws, ps_ws);
    gsave_active = 0;

transsprite_cleanup:
    if (gsave_active) {
        _kernel_oserror *grestore_err = output_grestore(ps_job_ws, ps_ws);
        if (!err)
            err = grestore_err;
    }
#if Medusa
    _kernel_oserror *freeErr = ps_ws->colourTrans32K.free();
    if (!err) err = freeErr;
#endif
    core_ws->passthrough = old_passthrough;
    return err;
}

_kernel_oserror *sprite_plotmasktransformed(uint32_t reason,
                                            const Sprite::Selector& sprite,
                                           uint32_t flags,
                                           const int32_t *source_rect,
                                           uint32_t gcol_action,
                                           const int32_t *matrix_or_coords,
                                           const ColourTransBlock *trans_table,
                                           CoreGlobalWorkspace *core_ws)
{
    return transsprite_plot(reason, sprite, flags,
                            (const IntRect *)source_rect, gcol_action, matrix_or_coords,
                            trans_table, core_ws);
}

_kernel_oserror *sprite_plotspritetransformed(uint32_t reason,
                                              const Sprite::Selector& sprite,
                                             uint32_t flags,
                                             const int32_t *source_rect,
                                             uint32_t gcol_action,
                                             const int32_t *matrix_or_coords,
                                             const ColourTransBlock *trans_table,
                                             CoreGlobalWorkspace *core_ws)
{
    return transsprite_plot(reason, sprite, flags,
                            (const IntRect *)source_rect, gcol_action, matrix_or_coords,
                            trans_table, core_ws);
}
