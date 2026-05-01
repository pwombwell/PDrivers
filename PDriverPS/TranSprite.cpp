#include "Core/PDriver.h"

#include "GlobalWS.h"
#include "JobWS.h"
#include "Output.h"
#include "PDriverPS.h"
#include "Private.h"
#include "Sprite.h"

#include "Common/ColTrans.h"
#include "Common/Sprite.h"

#include "Core/Constants.h"
#include "Core/InterceptManager.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include "RLib/Geometry.h"
#include "RLib/OS.h"
#include "RLib/Constants/Sprite.h"

#include <stddef.h>

static MyError transsprite_output_parallelogram_scaling(Sprite::ModeWord spriteMode,
                                                        uint32_t *log2bpc_out,
                                                        Output& output)
{
    MyError err;

    uint32_t log2bpp;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPP, log2bpp)) != nullptr)
        return err;

    uint32_t bits_per_pixel = 1u << log2bpp;

    if ((err = output.write(1)) != nullptr)
        return err;
    if ((err = output.write((int32_t)bits_per_pixel)) != nullptr)
        return err;
    if ((err = output.write(1)) != nullptr)
        return err;
    if ((err = output.write(1)) != nullptr)
        return err;
    if ((err = output.write("SS\n")) != nullptr)
        return err;
    if ((err = output.write((int32_t)bits_per_pixel)) != nullptr)
        return err;
    if ((err = output.write("SM\n")) != nullptr)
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
                                         JobWS& job)
{
    MyError err;
    Output& output(job.output());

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

    if ((err = output.write((int32_t)x_eig)) != nullptr)
        return err;
    if ((err = output.write((int32_t)bits_per_pixel)) != nullptr)
        return err;
    if ((err = output.write((int32_t)y_eig)) != nullptr)
        return err;
    if ((err = output.write(1)) != nullptr)
        return err;
    if ((err = output.write("SS\n")) != nullptr)
        return err;
    if ((err = output.write((int32_t)bits_per_pixel)) != nullptr)
        return err;
    if ((err = output.write("SM\n")) != nullptr)
        return err;

    uint32_t log2bpc;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPC, log2bpc)) != nullptr)
        return err;

    if (log2bpc_out)
        *log2bpc_out = log2bpc;

    if (job.document().sourceClipX() != 0 || job.document().sourceClipY() != 0) {
        if ((err = output.write(job.document().sourceClipX())) != nullptr)
            return err;
        if ((err = output.write((int32_t)bits_per_pixel)) != nullptr)
            return err;
        if ((err = output.write("mul ")) != nullptr)
            return err;
        if ((err = output.write(job.document().sourceClipY())) != nullptr)
            return err;
        if ((err = output.write("T\n")) != nullptr)
            return err;
    }

    return nullptr;
}

static MyError transsprite_plot(uint32_t reason,
                                const Sprite::Selector& sprite,
                                uint32_t flags,
                                const PixelRect* sourceRect,
                                Sprite::PlotAction plotAction,


                                const Draw::Matrix& matrix,
                                const Sprite::Coords& coords,


                                const ColourTrans::Block* table,
                                JobWS& job)
{
    MyError err;

    Output& output(job.output());
    PS::Document& document(job.document());

    bool gsave_active = false;
    Sprite::Palette palette;

    if ((flags & (1u << 1)) == 0)
        sourceRect = nullptr;

    bool is_mask = (reason & 0xffu) == SpriteReason_PlotMaskTransformed;
    bool is_parallelogram = !!(flags & 1u);
    bool useMask = !!(plotAction & Sprite::PlotAction_UseMask);
    uint32_t log2bpc = 0;

    if (table == (const ColourTrans::Block*)-1)
        table = nullptr;

#if Medusa
    ColourTransBlock32K colourTrans32K(job.m_colourTrans);
#endif

    ScopedPassthrough scopedPT(CoreWS::instance().m_interceptMgr, Passthrough_Sprite);

    Sprite::Info spriteInfo;
    if ((err = spriteInfo.get(sprite)) != nullptr)
        return err;

    PixelUnit srcWidth = (int32_t)spriteInfo.width();
    PixelUnit srcHeight = (int32_t)spriteInfo.height();
    OS::Mode spriteMode(spriteInfo.mode());

    if (sourceRect) {
        PixelRect src(*sourceRect);

        if (src.x0 < 0) src.x0 = 0;
        if (src.x0 >= srcWidth) src.x0 = srcWidth - 1;
        if (src.y0 < 0) src.y0 = 0;
        if (src.y0 >= srcHeight) src.y0 = srcHeight - 1;
        if (src.x1 < -1) src.x1 = -1;
        if (src.x1 > srcWidth) src.x1 = srcWidth;
        if (src.y1 < -1) src.y1 = -1;
        if (src.y1 > srcHeight) src.y1 = srcHeight;

        srcWidth = src.x1 - src.x0;
        if (srcWidth < 0) src.x0 = src.x1 + 1;
        srcHeight = src.y1 - src.y0;
        if (srcHeight < 0) src.y0 = src.y1 + 1;

        document.setSourceClip(src.x0, src.y0);
    } else {
        srcHeight = -srcHeight;
        document.clearSourceClip();
    }

#if PSCoordSpeedUps
    if ((err = ensure_OScoords(output, job)) != nullptr)
        goto transsprite_cleanup;
#endif
    if ((err = output_gsave(job)) != nullptr)
        goto transsprite_cleanup;
    gsave_active = true;

    if (srcWidth == 0 || srcHeight == 0) {
        err = output_grestore(job);
        gsave_active = false;
        goto transsprite_cleanup;
    }

    if (is_parallelogram) {
        for (int i = 0; i < 8; ++i) {
            if ((err = output.write(transformWords[i])) != nullptr)
                goto transsprite_cleanup;
        }
        if ((err = output.write(srcWidth)) != nullptr)
            goto transsprite_cleanup;
        if ((err = output.write(srcHeight)) != nullptr)
            goto transsprite_cleanup;
        if ((err = output.write("PAR\n")) != nullptr)
            goto transsprite_cleanup;

        if (srcWidth < 0) srcWidth = -srcWidth;
        if (srcHeight < 0) srcHeight = -srcHeight;

        if (!is_mask) {
            if ((err = sprite_checkR5bit4(sprite, plotAction, palette)) != nullptr)
                goto transsprite_cleanup;

            if (!spriteInfo.hasMask())
                useMask = false;
            
            if ((plotAction & Sprite::PlotAction_GCOLMask) != OS::GCOLAction_Src) {
                err = output_grestore(job);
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

                if (job.info.isColour()) {
                    if (log2bpp == 5u) {
                        err = output.write("1 32 1 1 SS  32 SM\n");
                        if (!err) {
                            err = sprite_output32bpp(sprite, spriteInfo,
                                                     srcWidth, srcHeight, useMask, job);
                        }
                    } else {
                        err = output.write("1 16 1 1 SS  16 SM\n");
                        if (!err) {
                            err = sprite_output16bpp(sprite, spriteInfo,
                                                     srcWidth, srcHeight, useMask, job);
                        }
                    }
                    {
                        MyError grestore_err = output_grestore(job);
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

        if ((err = transsprite_output_parallelogram_scaling(spriteMode, &log2bpc, output)) != nullptr)
            goto transsprite_cleanup;

        if (is_mask) {
            err = sprite_mask_commonoutput(sprite, spriteInfo, srcWidth, srcHeight, log2bpc, job);
        } else {
            Sprite::PlotAction action = Sprite::PlotAction(plotAction);
            if (useMask) {
                action = Sprite::PlotAction(action | Sprite::PlotAction_UseMask);
            }
            err = sprite_commonoutput(sprite, spriteInfo, srcWidth, srcHeight,
                                      table, palette, action, log2bpc, job);
        }
        if (err)
            goto transsprite_cleanup;

        err = output_grestore(job);
        gsave_active = false;
        goto transsprite_cleanup;
    }

    for (int i = 0; i < 6; ++i) {
        if ((err = output.write(transformWords[i])) != nullptr)
            goto transsprite_cleanup;
    }
    if ((err = output.write("SDM\n")) != nullptr)
        goto transsprite_cleanup;

    if (srcWidth < 0) srcWidth = -srcWidth;
    if (srcHeight < 0) srcHeight = -srcHeight;

    if (!is_mask) {
        if ((err = sprite_checkR5bit4(sprite, plotAction, palette)) != nullptr)
            goto transsprite_cleanup;

        if (!spriteInfo.hasMask())
            useMask = false;

    if ((plotAction & Sprite::PlotAction_GCOLMask) != OS::GCOLAction_Src) {
            err = output_grestore(job);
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
            if (job.info.isColour()) {
                uint32_t tmpLog2bpc = 0;
                if ((err = transsprite_outputscaling(spriteMode, &tmpLog2bpc, job)) != nullptr)
                    goto transsprite_cleanup;
                if (log2bpp == 5u) {
                    err = sprite_output32bpp(sprite, spriteInfo,
                                             srcWidth, srcHeight, useMask, job);
                } else {
                    err = sprite_output16bpp(sprite, spriteInfo,
                                             srcWidth, srcHeight, useMask, job);
                }
                {
                    MyError grestore_err = output_grestore(job);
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

    if ((err = transsprite_outputscaling(spriteMode, &log2bpc, job)) != nullptr)
        goto transsprite_cleanup;

    if (is_mask) {
        err = sprite_mask_commonoutput(sprite, spriteInfo, srcWidth, srcHeight, log2bpc, job);
    } else {
        Sprite::PlotAction action = Sprite::PlotAction(plotAction);
        if (useMask) {
            action = Sprite::PlotAction(action | Sprite::PlotAction_UseMask);
        }
        err = sprite_commonoutput(sprite, spriteInfo, srcWidth, srcHeight,
                                  table, palette, action, log2bpc, job);
    }
    if (err)
        goto transsprite_cleanup;

    err = output_grestore(job);
    gsave_active = false;

transsprite_cleanup:
    if (gsave_active) {
        MyError grestore_err = output_grestore(job);
        if (!err)
            err = grestore_err;
    }
#if Medusa
    // colourTrans32K will be auto-freed.
#endif
    // passthrough will be auto-reset

    return err;
}

MyError sprite_plotmasktransformed(uint32_t reason,
                                   const Sprite::Selector& sprite,
                                   uint32_t flags,
                                   const PixelRect* sourceRect,
                                   Sprite::PlotAction plotAction,
                                   const Draw::Matrix& matrix,
                                   CoreJobWS& coreJob)
{
    if (sourceRect == nullptr)
        flags &= ~(1u << 1);

    JobWS& job(toJobWS(coreJob));

    return transsprite_plot(reason, sprite, flags & ~1u,
                            sourceRect,
                            plotAction, matrix, nullptr, job);
}

MyError sprite_plotmasktransformed(uint32_t reason,
                                   const Sprite::Selector& sprite,
                                   uint32_t flags,
                                   const PixelRect* sourceRect,
                                   Sprite::PlotAction plotAction,
                                   const Sprite::Coords& coords,
                                   CoreJobWS& coreJob)
{
    if (sourceRect == nullptr)
        flags &= ~(1u << 1);

    JobWS& job(toJobWS(coreJob));

    return transsprite_plot(reason, sprite, flags | 1u,
                            sourceRect,
                            plotAction, coords, nullptr, job);
}

MyError sprite_plotspritetransformed(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     uint32_t flags,
                                     const PixelRect* sourceRect,
                                     Sprite::PlotAction plotAction,
                                     const Draw::Matrix& matrix,
                                     const ColourTrans::Block* colTrans,
                                     CoreJobWS& coreJob)
{
    if (sourceRect == nullptr)
        flags &= ~(1u << 1);

    JobWS& job(toJobWS(coreJob));

    return transsprite_plot(reason, sprite, flags & ~1u,
                            sourceRect,
                            plotAction, matrix, colTrans, job);
}

MyError sprite_plotspritetransformed(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     uint32_t flags,
                                     const PixelRect* sourceRect,
                                     Sprite::PlotAction plotAction,
                                     const Sprite::Coords& coords,
                                     const ColourTrans::Block* colTrans,
                                     CoreJobWS& coreJob)
{
    if (sourceRect == nullptr)
        flags &= ~(1u << 1);

    JobWS& job(toJobWS(coreJob));

    return transsprite_plot(reason, sprite, flags | 1u,
                            sourceRect,
                            plotAction, coords, colTrans, job);
}
