#include "Core/PDriver.h"

#include "GlobalWS.h"
#include "JobWS.h"
#include "PDriverPS.h"
#include "Private.h"
#include "Sprite.h"

#include "Common/ColTrans.h"
#include "Common/Sprite.h"

#include "Core/Constants.h"
#include "Core/Intercept.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include "RLib/Geometry.h"
#include "RLib/OS.h"
#include "RLib/Constants/Sprite.h"

#include <stddef.h>

static MyError transsprite_output_parallelogram_scaling(Sprite::ModeWord spriteMode,
                                                                uint32_t *log2bpc_out,
                                                                PDriverWS& psWS)
{
    MyError err;

    uint32_t log2bpp;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPP, log2bpp)) != nullptr)
        return err;

    uint32_t bits_per_pixel = 1u << log2bpp;

    if ((err = output_numberspace(1, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace((int32_t)bits_per_pixel, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(1, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(1, psWS)) != nullptr)
        return err;
    if ((err = output_immstring("SS\n", psWS)) != nullptr)
        return err;
    if ((err = output_numberspace((int32_t)bits_per_pixel, psWS)) != nullptr)
        return err;
    if ((err = output_immstring("SM\n", psWS)) != nullptr)
        return err;

    uint32_t log2bpc;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPC, log2bpc)) != nullptr)
        return err;

    if (log2bpc_out)
        *log2bpc_out = log2bpc;

    return nullptr;
}

static MyError transsprite_outputscaling(Sprite::ModeWord spriteMode,
                                                uint32_t *log2bpc_out,
                                                 JobWS& jobWS,
                                                 PDriverWS& psWS)
{
    MyError err;

    uint32_t xeigF, yeigF;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_XEigFactor, xeigF)) != nullptr)
        return err;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_YEigFactor, yeigF)) != nullptr)
        return err;

    uint32_t x_eig = 1u << xeigF;
    uint32_t y_eig = 1u << yeigF;

    uint32_t log2bpp;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPP, log2bpp)) != nullptr)
        return err;

    uint32_t bits_per_pixel = 1u << log2bpp;

    if ((err = output_numberspace((int32_t)x_eig, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace((int32_t)bits_per_pixel, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace((int32_t)y_eig, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(1, psWS)) != nullptr)
        return err;
    if ((err = output_immstring("SS\n", psWS)) != nullptr)
        return err;
    if ((err = output_numberspace((int32_t)bits_per_pixel, psWS)) != nullptr)
        return err;
    if ((err = output_immstring("SM\n", psWS)) != nullptr)
        return err;

    uint32_t log2bpc;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPC, log2bpc)) != nullptr)
        return err;

    if (log2bpc_out)
        *log2bpc_out = log2bpc;

    if (jobWS.document().sourceClipX() != 0 || jobWS.document().sourceClipY() != 0) {
        if ((err = output_numberspace(jobWS.document().sourceClipX(), psWS)) != nullptr)
            return err;
        if ((err = output_numberspace((int32_t)bits_per_pixel, psWS)) != nullptr)
            return err;
        if ((err = output_immstring("mul ", psWS)) != nullptr)
            return err;
        if ((err = output_numberspace(jobWS.document().sourceClipY(), psWS)) != nullptr)
            return err;
        if ((err = output_immstring("T\n", psWS)) != nullptr)
            return err;
    }

    return nullptr;
}

static MyError transsprite_plot(uint32_t reason,
                                        const Sprite::Selector& sprite,
                                        uint32_t flags,
                                        const IntRect *sourceRect,
                                        Sprite::TransformAction gcolAction,
                                        const int32_t *transformWords,
                                        const ColourTrans::Block* table,
                                        CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS *ps_job_ws = (JobWS *)ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    PS::Document& document(ps_job_ws->document());
    MyError err = nullptr;
    bool gsave_active = false;
    Sprite::Palette palette;
    int32_t srcWidth = 0;
    int32_t srcHeight = 0;

    if ((flags & (1u << 1)) == 0)
        sourceRect = nullptr;

    bool is_mask = (reason & 0xffu) == SpriteReason_PlotMaskTransformed;
    bool is_parallelogram = (flags & 1u) != 0u;
    bool useMask = !!(gcolAction & Sprite::PlotAction_UseMask);
    uint32_t log2bpc = 0;

    if (table == (const ColourTrans::Block*)-1)
        table = nullptr;

#if Medusa
    ColourTransBlock32K colourTrans32K;
#endif

    AutoPassthrough autoPT(ws.m_interceptMgr, Passthrough_Sprite);

    Sprite::Info spriteInfo;
    if ((err = spriteInfo.get(sprite)) != nullptr)
        return err;

    srcWidth = (int32_t)spriteInfo.width();
    srcHeight = (int32_t)spriteInfo.height();
    OS::Mode spriteMode(spriteInfo.mode());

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

        document.setSourceClip(srcx0, srcy0);
    } else {
        srcHeight = -srcHeight;
        document.clearSourceClip();
    }

#if PSCoordSpeedUps
    if ((err = ensure_OScoords(*ps_job_ws, psWS)) != nullptr)
        goto transsprite_cleanup;
#endif
    if ((err = output_gsave(*ps_job_ws, psWS)) != nullptr)
        goto transsprite_cleanup;
    gsave_active = true;

    if (srcWidth == 0 || srcHeight == 0) {
        err = output_grestore(*ps_job_ws, psWS);
        gsave_active = false;
        goto transsprite_cleanup;
    }

    if (is_parallelogram) {
        for (int i = 0; i < 8; ++i) {
            if ((err = output_numberspace(transformWords[i], psWS)) != nullptr)
                goto transsprite_cleanup;
        }
        if ((err = output_numberspace(srcWidth, psWS)) != nullptr)
            goto transsprite_cleanup;
        if ((err = output_numberspace(srcHeight, psWS)) != nullptr)
            goto transsprite_cleanup;
        if ((err = output_immstring("PAR\n", psWS)) != nullptr)
            goto transsprite_cleanup;

        if (srcWidth < 0) srcWidth = -srcWidth;
        if (srcHeight < 0) srcHeight = -srcHeight;

        if (!is_mask) {
            if ((err = sprite_checkR5bit4(sprite, gcolAction, palette)) != nullptr)
                goto transsprite_cleanup;

            if (!spriteInfo.hasMask())
                useMask = false;
            
            if ((gcolAction & Sprite::PlotAction_GCOLMask) != OS::GCOLAction_Src) {
                err = output_grestore(*ps_job_ws, psWS);
                gsave_active = false;
                goto transsprite_cleanup;
            }
        }

#if Medusa
        if (!is_mask) {
            uint32_t log2bpp;
            if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPP, log2bpp)) != nullptr)
                goto transsprite_cleanup;

            if (log2bpp == 4u || log2bpp == 5u) {
                Sprite::ModeWord modeWord(spriteInfo.mode());

                if (core_job_ws->info.isColour()) {
                    if (log2bpp == 5u) {
                        err = output_immstring("1 32 1 1 SS  32 SM\n", psWS);
                        if (!err) {
                            err = sprite_output32bpp(sprite, spriteInfo,
                                                     srcWidth, srcHeight, useMask, *ps_job_ws, psWS);
                        }
                    } else {
                        err = output_immstring("1 16 1 1 SS  16 SM\n", psWS);
                        if (!err) {
                            err = sprite_output16bpp(sprite, spriteInfo,
                                                     srcWidth, srcHeight, useMask, *ps_job_ws, psWS);
                        }
                    }
                    {
                        MyError grestore_err = output_grestore(*ps_job_ws, psWS);
                        gsave_active = false;
                        if (!err) err = grestore_err;
                    }
                    goto transsprite_cleanup;
                }

                if ((err = colourTrans32K.makeColourTable(modeWord)) != nullptr)
                    goto transsprite_cleanup;

                table = &colourTrans32K;

                Sprite::ModeWord greyMode = medusa_same_dpi_g256_mode(modeWord);

                spriteInfo.setMode(greyMode);
            }
        }
#endif

        if ((err = transsprite_output_parallelogram_scaling(spriteMode, &log2bpc, psWS)) != nullptr)
            goto transsprite_cleanup;

        if (is_mask) {
            err = sprite_mask_commonoutput(sprite, spriteInfo, srcWidth, srcHeight, log2bpc, ws);
        } else {
            Sprite::PlotAction action = Sprite::PlotAction(gcolAction);
            if (useMask) {
                action = Sprite::PlotAction(action | Sprite::PlotAction_UseMask);
            }
            err = sprite_commonoutput(sprite, spriteInfo, srcWidth, srcHeight,
                                      table, palette, action, log2bpc, ws);
        }
        if (err)
            goto transsprite_cleanup;

        err = output_grestore(*ps_job_ws, psWS);
        gsave_active = false;
        goto transsprite_cleanup;
    }

    for (int i = 0; i < 6; ++i) {
        if ((err = output_numberspace(transformWords[i], psWS)) != nullptr)
            goto transsprite_cleanup;
    }
    if ((err = output_immstring("SDM\n", psWS)) != nullptr)
        goto transsprite_cleanup;

    if (srcWidth < 0) srcWidth = -srcWidth;
    if (srcHeight < 0) srcHeight = -srcHeight;

    if (!is_mask) {
        if ((err = sprite_checkR5bit4(sprite, gcolAction, palette)) != nullptr)
            goto transsprite_cleanup;

        if (!spriteInfo.hasMask())
            useMask = false;

    if ((gcolAction & Sprite::PlotAction_GCOLMask) != OS::GCOLAction_Src) {
            err = output_grestore(*ps_job_ws, psWS);
            gsave_active = false;
            goto transsprite_cleanup;
        }
    }

#if Medusa
    if (!is_mask) {
        uint32_t log2bpp;
        if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPP, log2bpp)) != nullptr)
            goto transsprite_cleanup;
        if (log2bpp == 4u || log2bpp == 5u) {
            if (core_job_ws->info.isColour()) {
                uint32_t tmpLog2bpc = 0;
                if ((err = transsprite_outputscaling(spriteMode, &tmpLog2bpc, *ps_job_ws, psWS)) != nullptr)
                    goto transsprite_cleanup;
                if (log2bpp == 5u) {
                    err = sprite_output32bpp(sprite, spriteInfo,
                                             srcWidth, srcHeight, useMask, *ps_job_ws, psWS);
                } else {
                    err = sprite_output16bpp(sprite, spriteInfo,
                                             srcWidth, srcHeight, useMask, *ps_job_ws, psWS);
                }
                {
                    MyError grestore_err = output_grestore(*ps_job_ws, psWS);
                    gsave_active = false;
                    if (!err) err = grestore_err;
                }
                goto transsprite_cleanup;
            }

            Sprite::ModeWord modeWord(spriteInfo.mode());
            if ((err = colourTrans32K.makeColourTable(modeWord)) != nullptr)
                goto transsprite_cleanup;

            table = &colourTrans32K;
            
            Sprite::ModeWord greyMode = medusa_same_dpi_g256_mode(modeWord);
            
            spriteInfo.setMode(greyMode);
        }
    }
#endif

    if ((err = transsprite_outputscaling(spriteMode, &log2bpc, *ps_job_ws, psWS)) != nullptr)
        goto transsprite_cleanup;

    if (is_mask) {
        err = sprite_mask_commonoutput(sprite, spriteInfo, srcWidth, srcHeight, log2bpc, ws);
    } else {
        Sprite::PlotAction action = Sprite::PlotAction(gcolAction);
        if (useMask) {
            action = Sprite::PlotAction(action | Sprite::PlotAction_UseMask);
        }
        err = sprite_commonoutput(sprite, spriteInfo, srcWidth, srcHeight,
                                  table, palette, action, log2bpc, ws);
    }
    if (err)
        goto transsprite_cleanup;

    err = output_grestore(*ps_job_ws, psWS);
    gsave_active = false;

transsprite_cleanup:
    if (gsave_active) {
        MyError grestore_err = output_grestore(*ps_job_ws, psWS);
        if (!err)
            err = grestore_err;
    }
#if Medusa
    // colourTrans32K will be auto-freed.
#endif
    // passthrough will be auto-reset

    return err;
}

static const IntRect* transsprite_source_rect(const Rect<OS::Unit>* sourceRect,
                                              IntRect& rawRect)
{
    if (sourceRect == nullptr)
        return nullptr;

    rawRect.set(sourceRect->x0.raw(), sourceRect->y0.raw(),
                sourceRect->x1.raw(), sourceRect->y1.raw());
    return &rawRect;
}

static void transsprite_matrix(const Draw::Matrix& matrix, int32_t* raw)
{
    raw[0] = matrix.a.raw();
    raw[1] = matrix.b.raw();
    raw[2] = matrix.c.raw();
    raw[3] = matrix.d.raw();
    raw[4] = matrix.e.raw();
    raw[5] = matrix.f.raw();
}

static void transsprite_coords(const Sprite::Coords& coords, int32_t* raw)
{
    for (int i = 0; i < 4; ++i) {
        raw[i * 2] = coords[i].x.raw();
        raw[i * 2 + 1] = coords[i].y.raw();
    }
}

MyError sprite_plotmasktransformed(uint32_t reason,
                                   const Sprite::Selector& sprite,
                                   uint32_t flags,
                                   const Rect<OS::Unit>* sourceRect,
                                   uint32_t gcolAction,
                                   const Draw::Matrix& matrix,
                                   CoreJobWS& coreJob)
{
    IntRect rawRect;
    int32_t rawMatrix[6];
    transsprite_matrix(matrix, rawMatrix);
    if (sourceRect == nullptr)
        flags &= ~(1u << 1);

    CoreWS& ws = CoreWS::instance();
    (void)coreJob;
    return transsprite_plot(reason, sprite, flags & ~1u,
                            transsprite_source_rect(sourceRect, rawRect),
                            gcolAction, rawMatrix, nullptr, ws);
}

MyError sprite_plotmasktransformed(uint32_t reason,
                                   const Sprite::Selector& sprite,
                                   uint32_t flags,
                                   const Rect<OS::Unit>* sourceRect,
                                   uint32_t gcolAction,
                                   const Sprite::Coords& coords,
                                   CoreJobWS& coreJob)
{
    IntRect rawRect;
    int32_t rawCoords[8];
    transsprite_coords(coords, rawCoords);
    if (sourceRect == nullptr)
        flags &= ~(1u << 1);

    CoreWS& ws = CoreWS::instance();
    (void)coreJob;
    return transsprite_plot(reason, sprite, flags | 1u,
                            transsprite_source_rect(sourceRect, rawRect),
                            gcolAction, rawCoords, nullptr, ws);
}

MyError sprite_plotspritetransformed(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     uint32_t flags,
                                     const Rect<OS::Unit>* sourceRect,
                                     uint32_t gcolAction,
                                     const Draw::Matrix& matrix,
                                     const ColourTrans::Block* trans_table,
                                     CoreJobWS& coreJob)
{
    IntRect rawRect;
    int32_t rawMatrix[6];
    transsprite_matrix(matrix, rawMatrix);
    if (sourceRect == nullptr)
        flags &= ~(1u << 1);

    CoreWS& ws = CoreWS::instance();
    (void)coreJob;
    return transsprite_plot(reason, sprite, flags & ~1u,
                            transsprite_source_rect(sourceRect, rawRect),
                            gcolAction, rawMatrix, trans_table, ws);
}

MyError sprite_plotspritetransformed(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     uint32_t flags,
                                     const Rect<OS::Unit>* sourceRect,
                                     uint32_t gcolAction,
                                     const Sprite::Coords& coords,
                                     const ColourTrans::Block* trans_table,
                                     CoreJobWS& coreJob)
{
    IntRect rawRect;
    int32_t rawCoords[8];
    transsprite_coords(coords, rawCoords);
    if (sourceRect == nullptr)
        flags &= ~(1u << 1);

    CoreWS& ws = CoreWS::instance();
    (void)coreJob;
    return transsprite_plot(reason, sprite, flags | 1u,
                            transsprite_source_rect(sourceRect, rawRect),
                            gcolAction, rawCoords, trans_table, ws);
}
