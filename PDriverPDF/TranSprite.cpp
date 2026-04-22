#include "Core/PDriver.h"

#include "GlobalWS.h"
#include "JobWS.h"
#include "Output.h"
#include "PDriverPDF.h"
#include "Private.h"
#include "Sprite.h"

#include "Common/ColTrans.h"
#include "Common/Sprite.h"

#include "Core/Constants.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include "RLib/Constants/Sprite.h"
#include "RLib/Geometry.h"

#include <stddef.h>

struct ColourTransBlock;

static MyError transsprite_output_realspace(int32_t numerator,
                                            int32_t denominator,
                                            Output& output)
{
    MyError err = output.writeReal(numerator, denominator);
    if (err)
        return err;

    return output.write(' ');
}

static MyError transsprite_output_fixed16_16_space(int32_t value,
                                                   Output& output)
{
    return transsprite_output_realspace(value, 65536, output);
}

static MyError transsprite_output_fixed24_8_space(int32_t value,
                                                  Output& output)
{
    return transsprite_output_realspace(value, 256, output);
}

static MyError transsprite_output_integer_cm(int32_t a,
                                                     int32_t b,
                                                     int32_t c,
                                                     int32_t d,
                                                     int32_t e,
                                                     int32_t f,
                                             Output& output)
{
    MyError err = output.writeSpace(a);
    if (err) {
        return err;
    }
    err = output.writeSpace(b);
    if (err) {
        return err;
    }
    err = output.writeSpace(c);
    if (err) {
        return err;
    }
    err = output.writeSpace(d);
    if (err) {
        return err;
    }
    err = output.writeSpace(e);
    if (err) {
        return err;
    }
    err = output.writeSpace(f);
    if (err) {
        return err;
    }
    return output.write("cm\n");
}

static MyError transsprite_plot(uint32_t reason,
                                         const Sprite::Selector& sprite,
                                         uint32_t flags,
                                         const IntRect* sourceRect,
                                         Sprite::TransformAction gcolAction,
                                         const int32_t *transformWords,
                                         const ColourTrans::Block* table,
                                         CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS *ps_job_ws = (JobWS *)ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    Output output(*ps_job_ws);
    MyError err;
    int gsave_active = 0;
    Sprite::Palette palette;

    Sprite::Info spriteInfo;
    if ((err = spriteInfo.get(sprite)) != nullptr)
        return err;

    if ((flags & 1u<<1) == 0)
        sourceRect = nullptr;

    bool is_mask = (reason & 0xff) == SpriteReason_PlotMaskTransformed; // Put the mask flag somewhere safe
    bool is_parallelogram = (flags & 1u) != 0u;

    bool useMask = !!(gcolAction & Sprite::PlotAction_UseMask);

    if (table == (const ColourTrans::Block*)-1)
        table = nullptr;

#if Medusa
    ColourTransBlock32K colourTrans32K;
#endif

    Passthrough old_passthrough = ws.m_interceptMgr.getPassthrough();
    psWS.globaltempws.spritePlotting.sprpassthrough = (uint8_t)old_passthrough;
    ws.m_interceptMgr.addPassthrough(Passthrough_Sprite);

    int32_t spriteWidth = spriteInfo.width();
    int32_t spriteHeight = spriteInfo.height();

    if (sourceRect) {
        // Subrect case - pointed to by sourceRect.
        IntRect srcRect = *sourceRect;

        // Clip to sprite size.
        // x0/y0 are clamped to [0 .. w-1] / [0 .. h-1]
        // x1/y1 are clamped to [-1 .. w] / [-1 .. h]
        if (srcRect.x0 < 0) srcRect.x0 = 0;
        if (srcRect.x0 >= spriteWidth) srcRect.x0 = spriteWidth - 1;
        if (srcRect.y0 < 0) srcRect.y0 = 0;
        if (srcRect.y0 >= spriteHeight) srcRect.y0 = spriteHeight - 1;

        if (srcRect.x1 < -1) srcRect.x1 = -1;
        if (srcRect.x1 > spriteWidth) srcRect.x1 = spriteWidth;
        if (srcRect.y1 < -1) srcRect.y1 = -1;
        if (srcRect.y1 > spriteHeight) srcRect.y1 = spriteHeight;

        // Determine actual width/height. If negative, alter start position
        // so that x0,y0 is the bottom-left pixel required.
        spriteWidth = srcRect.x1 - srcRect.x0;
        if (spriteWidth < 0) srcRect.x0 = srcRect.x1 + 1;

        spriteHeight = srcRect.y1 - srcRect.y0;
        if (spriteHeight < 0) srcRect.y0 = srcRect.y1 + 1;

        // srcRect.x0/srcRect.y0 is now the bottom-left point in the source sprite.
        ps_job_ws->sourceclip_x = srcRect.x0;
        ps_job_ws->sourceclip_y = srcRect.y0;
    } else {
        // Transform case (flip vertically)
        spriteHeight = -spriteHeight;
        ps_job_ws->sourceclip_x = 0;
        ps_job_ws->sourceclip_y = 0;
    }

    // Flipped only applies to the parallelogram case, not transform case.
    bool flippedX = false, flippedY = false;

    if (spriteWidth < 0)  { flippedX = true; spriteWidth = -spriteWidth; }
    if (spriteHeight < 0) { flippedY = true; spriteHeight = -spriteHeight; }

    Geometry::Size<uint32_t> clip(spriteWidth, spriteHeight); // potentially clipped size

#if PSCoordSpeedUps
    err = ensure_OScoords(output, *ps_job_ws);
    if (err) {
        goto transsprite_cleanup;
    }
#endif
    err = output_gsave(output, *ps_job_ws);
    if (err) {
        goto transsprite_cleanup;
    }
    gsave_active = true;

    if (spriteWidth == 0 || spriteHeight == 0) {
        err = output_grestore(output, *ps_job_ws);
        gsave_active = false;
        goto transsprite_cleanup;
    }


    if (!is_mask && (err = sprite_checkR5bit4(sprite, gcolAction, palette)) != nullptr)
        goto transsprite_cleanup;

    if (!is_mask) {
        if (!spriteInfo.hasMask())
            useMask = false;

        if ((gcolAction & Sprite::PlotAction_GCOLMask) != OS::GCOLAction_Src) {
            err = output_grestore(output, *ps_job_ws);
            gsave_active = false;
            goto transsprite_cleanup;
        }
    }

#if Medusa
    if (!is_mask) {
        uint32_t log2bpp;
        if ((err = OS::xreadModeVariable(spriteInfo.mode(), OS::ModeVar_Log2BPP, log2bpp)) != nullptr)
            goto transsprite_cleanup;

        bool isMono = !core_job_ws->info.isColour();
        if (isMono && (log2bpp == 4 || log2bpp == 5)) {
            Sprite::ModeWord modeWord(spriteInfo.mode());

            // Check whether the user has asked to use the sprite's palette, rather
            // than the translation table.  Adjust if so.
            if ((err = colourTrans32K.makeColourTable(modeWord)) != nullptr)
                goto transsprite_cleanup;

            table = &colourTrans32K;

            Sprite::ModeWord greyMode = medusa_same_dpi_g256_mode(modeWord);

            spriteInfo.setMode(greyMode);
        }
    }
#endif

    if (is_parallelogram) {
        const int32_t *p = transformWords;
        int32_t x0 = p[0];
        int32_t y0 = p[1];
        int32_t x1 = p[2];
        int32_t y1 = p[3];
        int32_t x2 = p[4];
        int32_t y2 = p[5];
        int32_t x3 = p[6];
        int32_t y3 = p[7];

        // Acorn docs: with a destination parallelogram, swapped x0/x1 and/or y0/y1
        // reflects the image. We model that by swapping the destination corners.
        // Corner mapping (source -> destination):
        //   (x0,y1)->(X0,Y0), (x1,y1)->(X1,Y1), (x1,y0)->(X2,Y2), (x0,y0)->(X3,Y3)
        // Reflect in X: swap left/right corners. Reflect in Y: swap top/bottom corners.
        if (flippedX) {
            int32_t tx, ty;
            tx = x0; ty = y0; x0 = x1; y0 = y1; x1 = tx; y1 = ty; // swap 0 <-> 1
            tx = x3; ty = y3; x3 = x2; y3 = y2; x2 = tx; y2 = ty; // swap 3 <-> 2
        }
        if (flippedY) {
            int32_t tx, ty;
            tx = x0; ty = y0; x0 = x3; y0 = y3; x3 = tx; y3 = ty; // swap 0 <-> 3
            tx = x1; ty = y1; x1 = x2; y1 = y2; x2 = tx; y2 = ty; // swap 1 <-> 2
        }

        int32_t a = x1 - x0;
        int32_t b = y1 - y0;
        int32_t c = x3 - x0;
        int32_t d = y3 - y0;
        int32_t e = x0;
        int32_t f = y0;

        if ((err = transsprite_output_fixed24_8_space(a, output)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed24_8_space(b, output)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed24_8_space(c, output)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed24_8_space(d, output)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed24_8_space(e, output)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed24_8_space(f, output)) != nullptr)
            goto transsprite_cleanup;
        if ((err = output.write("cm\n")) != nullptr)
            goto transsprite_cleanup;
    } else {
        const int32_t *p = transformWords;

        if ((err = transsprite_output_fixed16_16_space(p[0], output)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed16_16_space(p[1], output)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed16_16_space(p[2], output)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed16_16_space(p[3], output)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed24_8_space(p[4], output)) != nullptr)
            goto transsprite_cleanup;
        if ((err = transsprite_output_fixed24_8_space(p[5], output)) != nullptr)
            goto transsprite_cleanup;
        if ((err = output.write("cm\n")) != nullptr)
            goto transsprite_cleanup;

        uint32_t eigX, eigY;
        if ((err = OS::xreadModeVariable(spriteInfo.mode(), OS::ModeVar_XEigFactor, eigX)) != nullptr)
            goto transsprite_cleanup;
        if ((err = OS::xreadModeVariable(spriteInfo.mode(), OS::ModeVar_YEigFactor, eigY)) != nullptr)
            goto transsprite_cleanup;

        int32_t eigScaleX = (int32_t)(1u << eigX);
        int32_t eigScaleY = (int32_t)(1u << eigY);

        if ((err = transsprite_output_integer_cm(eigScaleX, 0, 0, eigScaleY, 0, 0, output)) != nullptr)
            goto transsprite_cleanup;

        if (ps_job_ws->sourceclip_x != 0 || ps_job_ws->sourceclip_y != 0) {
            if ((err = transsprite_output_integer_cm(1, 0, 0, 1,
                                                     ps_job_ws->sourceclip_x,
                                                     ps_job_ws->sourceclip_y, output)) != nullptr)
                goto transsprite_cleanup;
        }

        if ((err = transsprite_output_integer_cm(spriteWidth, 0, 0, spriteHeight, 0, 0, output)) != nullptr)
            goto transsprite_cleanup;
    }

    if (is_mask) {
        err = sprite_mask_commonoutput(sprite, spriteInfo, clip, ws);
    } else {
        err = sprite_commonoutput(sprite, spriteInfo, clip,
                                  table, palette, useMask, 0,
                                  ws);
    }
    if (err) {
        goto transsprite_cleanup;
    }

    err = output_grestore(output, *ps_job_ws);
    gsave_active = false;

transsprite_cleanup:
    if (gsave_active) {
        MyError grestore_err = output_grestore(output, *ps_job_ws);
        if (!err) {
            err = grestore_err;
        }
    }
#if Medusa
    // colourTrans32K will free up in its destructor.
#endif
    ws.m_interceptMgr.setPassthrough(old_passthrough);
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
                            Sprite::TransformAction(gcolAction),
                            rawMatrix, nullptr, ws);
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
                            Sprite::TransformAction(gcolAction),
                            rawCoords, nullptr, ws);
}

MyError sprite_plotspritetransformed(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     uint32_t flags,
                                     const Rect<OS::Unit>* sourceRect,
                                     uint32_t gcolAction,
                                     const Draw::Matrix& matrix,
                                     const ColourTrans::Block* table,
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
                            Sprite::TransformAction(gcolAction),
                            rawMatrix, table, ws);
}

MyError sprite_plotspritetransformed(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     uint32_t flags,
                                     const Rect<OS::Unit>* sourceRect,
                                     uint32_t gcolAction,
                                     const Sprite::Coords& coords,
                                     const ColourTrans::Block* table,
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
                            Sprite::TransformAction(gcolAction),
                            rawCoords, table, ws);
}
