#include "PDriverPDF/Sprite.h"

#include <stddef.h>

#include "Core/Constants.h"
#include "Core/Sprite.h"
#include "Core/OS.h"
#include "PDriverPDF/GlobalWS.h"
#include "PDriverPDF/JobWS.h"
#include "PDriverPDF/PDriverPDF.h"
#include "PDriverPDF/Private.h"

struct ColourTransBlock;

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

static _kernel_oserror *transsprite_plot(uint32_t reason,
                                         const OS_SpriteOp::Area* area,
                                         OS_SpriteOp::Id id,
                                         uint32_t flags,
                                         const int32_t *source_rect,
                                         uint32_t gcol_action,
                                         const int32_t *matrix_or_coords,
                                         const ColourTransBlock* table,
                                         CoreGlobalWorkspace *core_ws)
{
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err;
    int gsave_active = 0;
    uint32_t reason_low = 0;
    int is_mask = 0;
    int is_parallelogram = 0;
    uint32_t action = 0;
    const OS::SpritePalette* palette = nullptr;

    OS_SpriteOp::Flags areaValue = OS_SpriteOp::Flags(reason & ~0xff);

    int spriteWidth, spriteHeight;
    OS::Mode spriteMode;
    bool maskExists;

    if (table == (const ColourTransBlock*)-1)
        table = nullptr;

#if Medusa
    sprite_clear32Ktable(ps_ws);
#endif

    uint8_t old_passthrough = core_ws->passthrough;
    ps_ws->globaltempws[sprpassthrough] = old_passthrough;
    core_ws->passthrough = (uint8_t)(old_passthrough | passthrough_spr);

    if ((err = OS_SpriteOp::xreadSpriteInfo(areaValue, area, id,
                                            spriteWidth, spriteHeight,
                                            maskExists, spriteMode)) != nullptr)
        goto transsprite_cleanup;

    if ((flags & 2u) != 0u) {
        int32_t srcx0 = source_rect[0];
        int32_t srcy0 = source_rect[1];
        int32_t srcx1 = source_rect[2];
        int32_t srcy1 = source_rect[3];

        if (srcx0 < 0)
            srcx0 = 0;

        if (srcx0 >= spriteWidth) 
            srcx0 = spriteWidth - 1;

        if (srcy0 < 0) 
            srcy0 = 0;

        if (srcy0 >= spriteHeight) 
            srcy0 = spriteHeight - 1;

        if (srcx1 < -1) 
            srcx1 = -1;

        if (srcx1 > spriteWidth) 
            srcx1 = spriteWidth;

        if (srcy1 < -1) 
            srcy1 = -1;

        if (srcy1 > spriteHeight) 
            srcy1 = spriteHeight;

        spriteWidth = srcx1 - srcx0;
        if (spriteWidth < 0) 
            srcx0 = srcx1 + 1;

        spriteHeight = srcy1 - srcy0;
        if (spriteHeight < 0) 
            srcy0 = srcy1 + 1;

        ps_job_ws->sourceclip_x = srcx0;
        ps_job_ws->sourceclip_y = srcy0;
    } else {
        spriteHeight = -spriteHeight;
        ps_job_ws->sourceclip_x = 0;
        ps_job_ws->sourceclip_y = 0;
    }

    if (spriteWidth < 0)
        spriteWidth = -spriteWidth;

    if (spriteHeight < 0)
        spriteHeight = -spriteHeight;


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

    if (spriteWidth == 0 || spriteHeight == 0) {
        err = output_grestore(ps_job_ws, ps_ws);
        gsave_active = 0;
        goto transsprite_cleanup;
    }

    reason_low = reason & 0xFFu;
    is_mask = (reason_low == SpriteReason_PlotMaskTransformed); // Put the mask flag somewhere safe
    is_parallelogram = (flags & 1u) != 0u;
    action = gcol_action & 0xFu;

    if (!is_mask && (err = sprite_checkR5bit4(areaValue, area, id,
                                              gcol_action, palette)) != nullptr)
        goto transsprite_cleanup;

    if (!is_mask) {
        if (maskExists) {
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
        int log2bpp;
        uint32_t psr;
        if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPP, log2bpp, psr)) != nullptr)
            goto transsprite_cleanup;

        bool isMono = (core_job_ws->info.features & PDriverInfo::Colour_Colour) == 0;
        if (isMono && (log2bpp == 4 || log2bpp == 5)) {
            OS_SpriteOp::ModeWord modeWord(spriteMode);

            // Check whether the user has asked to use the sprite's palette, rather
            // than the translation table.  Adjust if so.
            if ((err = sprite_make32Ktable(modeWord, table, ps_ws)) != nullptr)
                goto transsprite_cleanup;

            spriteMode = medusa_same_dpi_g256_mode(modeWord);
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

        if ((err = transsprite_output_fixed24_8_space(a, ps_ws)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed24_8_space(b, ps_ws)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed24_8_space(c, ps_ws)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed24_8_space(d, ps_ws)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed24_8_space(e, ps_ws)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed24_8_space(f, ps_ws)) != nullptr)
            goto transsprite_cleanup;
        if ((err = output_immstring("cm\n", ps_ws)) != nullptr)
            goto transsprite_cleanup;
    } else {
        const int32_t *p = matrix_or_coords;

        if ((err = transsprite_output_fixed16_16_space(p[0], ps_ws)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed16_16_space(p[1], ps_ws)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed16_16_space(p[2], ps_ws)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed16_16_space(p[3], ps_ws)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed24_8_space(p[4], ps_ws)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed24_8_space(p[5], ps_ws)) != nullptr)
            goto transsprite_cleanup;
        if ((err = output_immstring("cm\n", ps_ws)) != nullptr)
            goto transsprite_cleanup;

        int32_t eigX, eigY;
        uint32_t psr;
        if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_XEigFactor, eigX, psr)) != nullptr)
            goto transsprite_cleanup;
        if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_YEigFactor, eigY, psr)) != nullptr)
            goto transsprite_cleanup;

        int32_t eigScaleX = (int32_t)(1u << eigX);
        int32_t eigScaleY = (int32_t)(1u << eigY);

        if ((err = transsprite_output_integer_cm(eigScaleX, 0, 0, eigScaleY, 0, 0, ps_ws)) != nullptr)
            goto transsprite_cleanup;

        if (ps_job_ws->sourceclip_x != 0 || ps_job_ws->sourceclip_y != 0) {
            if ((err = transsprite_output_integer_cm(1, 0, 0, 1,
                                                     ps_job_ws->sourceclip_x,
                                                     ps_job_ws->sourceclip_y, ps_ws)) != nullptr)
                goto transsprite_cleanup;
        }

        if ((err = transsprite_output_integer_cm(spriteWidth, 0, 0, spriteHeight, 0, 0, ps_ws)) != nullptr)
            goto transsprite_cleanup;
    }

    if (is_mask) {
        err = sprite_mask_commonoutput(areaValue, area, id,
                                       spriteWidth, spriteHeight, spriteMode,
                                       maskExists, 0,
                                       core_ws);
    } else {
        err = sprite_commonoutput(areaValue, area, id,
                                  spriteWidth, spriteHeight, spriteMode,
                                  table, palette, action, 0,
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

// Entry point from Device.h
_kernel_oserror *sprite_plotmasktransformed(uint32_t reason,
                                            const OS_SpriteOp::Area* area,
                                            OS_SpriteOp::Id id,
                                            uint32_t flags,
                                            const int32_t *source_rect,
                                            uint32_t gcol_action,
                                            const int32_t *matrix_or_coords,
                                            const ColourTransBlock *table,
                                            CoreGlobalWorkspace *core_ws) {
    return transsprite_plot(reason, area, id, flags,
                            source_rect, gcol_action, matrix_or_coords,
                            table, core_ws);
}

// Entry point from Device.h
_kernel_oserror *sprite_plotspritetransformed(uint32_t reason,
                                              const OS_SpriteOp::Area* area,
                                              OS_SpriteOp::Id id,
                                              uint32_t flags,
                                              const int32_t *source_rect,
                                              uint32_t gcol_action,
                                              const int32_t *matrix_or_coords,
                                              const ColourTransBlock* table,
                                              CoreGlobalWorkspace *core_ws)
{
    return transsprite_plot(reason, area, id, flags,
                            source_rect, gcol_action, matrix_or_coords,
                            table, core_ws);
}
