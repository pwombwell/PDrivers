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

static MyError handleParallelogram(Output& output, TransformedSprite& block,
                                   Sprite::Info& spriteInfo,
                                   Sprite::Pixels srcWidth, Sprite::Pixels srcHeight,
                                   JobWS& job)
{
    MyError err;
    bool useMask = !!(block.plotAction & Sprite::PlotAction_UseMask);

    for (int i = 0; i < 4; ++i) {
        if ((err = output.write(block.coords[i].x)) != nullptr)
            return err;
        if ((err = output.write(block.coords[i].y)) != nullptr)
            return err;
    }
    if ((err = output.write(srcWidth)) != nullptr)
        return err;
    if ((err = output.write(srcHeight)) != nullptr)
        return err;
    if ((err = output.write("PAR\n")) != nullptr)
        return err;

    if (srcWidth < 0) srcWidth = -srcWidth;
    if (srcHeight < 0) srcHeight = -srcHeight;

    Sprite::Palette palette;

    if (!block.isMaskPlot()) {
        if ((err = sprite_checkR5bit4(block.sprite, block.plotAction, palette)) != nullptr)
            return err;

        if (!spriteInfo.hasMask())
            useMask = false;
        
        if ((block.plotAction & Sprite::PlotAction_GCOLMask) != OS::GCOLAction_Src)
            return nullptr;
    }

    OS::Mode spriteMode(spriteInfo.mode());

#if Medusa
    ColourTransBlock32K colourTrans32K(job.m_colourTrans);

    if (!block.isMaskPlot()) {
        uint32_t log2bpp;
        if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPP, log2bpp)) != nullptr)
            return err;

        if (log2bpp == 4u || log2bpp == 5u) {
            Sprite::ModeWord modeWord(spriteInfo.mode());

            if (job.info.isColour()) {
                if (log2bpp == 5u) {
                    err = output.write("1 32 1 1 SS  32 SM\n");
                    if (!err) {
                        err = sprite_output32bpp(block.sprite, spriteInfo,
                                                 srcWidth, srcHeight, useMask, job);
                    }
                } else {
                    err = output.write("1 16 1 1 SS  16 SM\n");
                    if (!err) {
                        err = sprite_output16bpp(block.sprite, spriteInfo,
                                                 srcWidth, srcHeight, useMask, job);
                    }
                }

                return err;
            }

            if ((err = colourTrans32K.makeColourTable(modeWord)) != nullptr)
                return err;

            block.colTable = &colourTrans32K;

            Sprite::ModeWord greyMode = medusa_same_dpi_g256_mode(modeWord);

            spriteInfo.setMode(greyMode);
        }
    }
#endif

    if ((err = transsprite_output_parallelogram_scaling(spriteMode, output)) != nullptr)
        return err;

    uint32_t log2bpc;
    if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPC, log2bpc)) != nullptr)
        return err;

    if (block.isMaskPlot()) {
        err = sprite_mask_commonoutput(block.sprite, spriteInfo, srcWidth, srcHeight, log2bpc, job);
    } else {
        Sprite::PlotAction action = Sprite::PlotAction(block.plotAction);
        if (useMask) {
            action = Sprite::PlotAction(action | Sprite::PlotAction_UseMask);
        }
        err = sprite_commonoutput(block.sprite, spriteInfo, srcWidth, srcHeight,
                                  block.colTable, palette, action, log2bpc, job);
    }

    return err;
}

static MyError handleMatrix(Output& output, Sprite::Info& spriteInfo,
                            Sprite::Pixels spriteWidth, Sprite::Pixels spriteHeight,
                            TransformedSprite& block, JobWS& job)
{
    MyError err;
    bool useMask = !!(block.plotAction & Sprite::PlotAction_UseMask);

    if ((err = output.write(block.matrix.a.raw())) != nullptr)
        return err;
    if ((err = output.write(block.matrix.b.raw())) != nullptr)
        return err;
    if ((err = output.write(block.matrix.c.raw())) != nullptr)
        return err;
    if ((err = output.write(block.matrix.d.raw())) != nullptr)
        return err;
    if ((err = output.write(block.matrix.e.raw())) != nullptr)
        return err;
    if ((err = output.write(block.matrix.f.raw())) != nullptr)
        return err;

    if ((err = output.write("SDM\n")) != nullptr)
        return err;

    if (spriteWidth < 0) spriteWidth = -spriteWidth;
    if (spriteHeight < 0) spriteHeight = -spriteHeight;

    Sprite::Palette palette;

    if (!block.isMaskPlot()) {
        if ((err = sprite_checkR5bit4(block.sprite, block.plotAction, palette)) != nullptr)
            return err;

        if (!spriteInfo.hasMask())
            useMask = false;
    }

    if ((block.plotAction & Sprite::PlotAction_GCOLMask) != OS::GCOLAction_Src)
        return nullptr;

    OS::Mode spriteMode(spriteInfo.mode());
#if Medusa
    ColourTransBlock32K colourTrans32K(job.m_colourTrans);

    if (!block.isMaskPlot()) {
        uint32_t log2bpp;
        if ((err = OS::xreadModeVariable(spriteMode, OS::ModeVar_Log2BPP, log2bpp)) != nullptr)
            return err;

        if (log2bpp == 4u || log2bpp == 5u) {
            if (job.info.isColour()) {
                uint32_t tmpLog2bpc = 0;
                if ((err = transsprite_outputscaling(spriteMode, &tmpLog2bpc, job)) != nullptr)
                    return err;

                if (log2bpp == 5) {
                    err = sprite_output32bpp(block.sprite, spriteInfo,
                                             spriteWidth, spriteHeight, useMask, job);
                } else {
                    err = sprite_output16bpp(block.sprite, spriteInfo,
                                             spriteWidth, spriteHeight, useMask, job);
                }

                return nullptr;
            }

            Sprite::ModeWord modeWord(spriteInfo.mode());
            if ((err = colourTrans32K.makeColourTable(modeWord)) != nullptr)
                return err;

            block.colTable = &colourTrans32K;
            
            Sprite::ModeWord greyMode = medusa_same_dpi_g256_mode(modeWord);
            
            spriteInfo.setMode(greyMode);
        }
    }
#endif

    uint32_t log2bpc;
    if ((err = transsprite_outputscaling(spriteMode, &log2bpc, job)) != nullptr)
        return err;

    if (block.isMaskPlot()) {
        err = sprite_mask_commonoutput(block.sprite, spriteInfo, spriteWidth, spriteHeight, log2bpc, job);
    } else {
        Sprite::PlotAction action = Sprite::PlotAction(block.plotAction);

        if (useMask)
            action = Sprite::PlotAction(action | Sprite::PlotAction_UseMask);

        err = sprite_commonoutput(block.sprite, spriteInfo, spriteWidth, spriteHeight,
                                  block.colTable, palette, action, log2bpc, job);
    }

    return err;
}

MyError sprite_plottransformed(TransformedSprite& block, CoreJobWS& coreJob)
{
    MyError err;
    JobWS& job(toJobWS(coreJob));

    Output& output(job.output());
    PS::Document& document(job.document());

    uint32_t log2bpc = 0;

    ScopedPassthrough scopedPT(CoreWS::instance().m_interceptMgr, Passthrough_Sprite);

    Sprite::Info spriteInfo;
    if ((err = spriteInfo.get(block.sprite)) != nullptr)
        return err;

    Sprite::Pixels srcWidth = spriteInfo.width();
    Sprite::Pixels srcHeight = spriteInfo.height();

    if (block.sourceRect) {
        Sprite::PixelRect src(*block.sourceRect);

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
        return err;
#endif
    if ((err = output_gsave(job)) != nullptr)
        return err;
    // From here onwards, non-error returns must return via output_grestore().

    if (srcWidth == 0 || srcHeight == 0)
        return output_grestore(job);

    if (block.isParallelogram())
        err = handleParallelogram(output, block, spriteInfo, srcWidth, srcHeight, job);
    else
        err = handleMatrix(output, spriteInfo, srcWidth, srcHeight, block, job);

    if (err)
        return err;

    // colourTrans32K will be auto-freed.
    // passthrough will be auto-reset

    return output_grestore(job);
}
