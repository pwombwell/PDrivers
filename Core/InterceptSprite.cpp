#include "PDriver.h"
#include "InterceptSprite.h"

#include "Colour.h"
#include "Constants.h"
#include "Device.h"
#include "InterceptWrch.h"
#include "Job.h"
#include "MsgCode.h"
#include "Workspace.h"

#include "cmhg.h"

#include "RLib/Constants/Sprite.h"
#include "RLib/OS/Sprite.h"

#include "swis.h"

static const uint32_t SpriteV = 0x1Fu;

bool InterceptSprite::supportedReason(uint32_t reason)
{
    switch (reason) {
    case SpriteReason_SelectSprite:
    case SpriteReason_PutSprite:
    case SpriteReason_PutSpriteUserCoords:
    case SpriteReason_PlotMask:
    case SpriteReason_PlotMaskUserCoords:
    case SpriteReason_PlotMaskScaled:
    case SpriteReason_PutSpriteScaled:
    case SpriteReason_PlotMaskTransformed:
    case SpriteReason_PutSpriteTransformed:
        return true;

    default:
        return false;
    }
}

bool InterceptSprite::badReason(uint32_t reason)
{
    switch (reason) {
    case SpriteReason_ScreenSave:
    case SpriteReason_ScreenLoad:
    case SpriteReason_GetSprite:
    case SpriteReason_GetSpriteUserCoords:
    case SpriteReason_PutSpriteGreyScaled:
        return true;

    default:
        return false;
    }
}

VectorReturn InterceptSprite::finish(MyError err, ScopedEscapeEnable& esc)
{
    MyError escapeErr = esc.disableAndCheck();
    if (escapeErr != nullptr)
        err = escapeErr;

    if (err != nullptr)
        return m_job.makePersistentError(err);

    return VectorReturn::claim();
}

// `intsprite_selectsprite`
// Deal with SelectSprite by allowing it through if R0 >= &100, and telling
// the VDU interception code to select the sprite if R0 < &100.
VectorReturn InterceptSprite::handleSelect(uint32_t reason,
                                           const Sprite::Selector& sprite)
{
    if (reason >= 0x100)
        return VectorReturn::pass();

    MyError err;
    if (m_job.hasPersistentError())
        return m_job.getPersistentError();

    if ((err = wrch_selectsprite(sprite, m_job)) != nullptr)
        return m_job.makePersistentError(err);

    return VectorReturn::claim();
}

// `intsprite_scaledput`
VectorReturn InterceptSprite::handlePut(uint32_t reason,
                                        const Sprite::Selector& sprite,
                                        Point<OS::Unit> point,
                                        Sprite::PlotAction plotAction,
                                        const Sprite::ScaleFactor* scale,
                                        const ColourTrans::Block* colTrans)
{
    if (m_job.hasPersistentError())
        return m_job.getPersistentError();

    MyError err;
    ScopedEscapeEnable esc(m_ws.m_escapeState);
    if ((err = esc.enable()) != nullptr)
        return err;

    if ((err = vdu5_flush(m_job)) != nullptr) {
        debugLog("handlePut: vdu5_flush error %08x '%s'\n",
                 err.errnum(), err.message());
        return finish(err, esc);
    }

    debugLog("handlePut: entry reason=%08x point=[%d,%d] plotAction(raw)=%08x scale=%08x colTrans=%08x\n",
             reason, point.x, point.y, uint32_t(plotAction),
             uint32_t(uintptr_t(scale)), uint32_t(uintptr_t(colTrans)));

    // Preserving bits 4,5 of R5 ("use palette","wide table" flags),
    // reduce the GCOL action to the range 0-15, then ignore calls
    // that specify a non-overwrite action.
    // gcolAction &= OS::GCOLAction(63); // Norcroft no like (namespace?).
    plotAction = Sprite::PlotAction(plotAction & Sprite::PlotAction(63));
    debugLog("handlePut: masked plotAction=%08x low=%u useMask=%u ignoreTrans=%u wide=%u dither=%u colourMap=%u\n",
             uint32_t(plotAction),
             uint32_t(plotAction & Sprite::PlotAction_GCOLMask),
             (uint32_t(plotAction) & uint32_t(Sprite::PlotAction_UseMask)) != 0,
             (uint32_t(plotAction) & uint32_t(Sprite::PlotAction_IgnoreColTrans)) != 0,
             (uint32_t(plotAction) & uint32_t(Sprite::PlotAction_WideColTrans)) != 0,
             (uint32_t(plotAction) & uint32_t(Sprite::PlotAction_Dither)) != 0,
             (uint32_t(plotAction) & uint32_t(Sprite::PlotAction_ColourMap)) != 0);
    if ((plotAction & Sprite::PlotAction_GCOLMask) != OS::GCOLAction_Src) {
        debugLog("handlePut: skipping non-src plotAction=%08x\n", uint32_t(plotAction));
        return finish(nullptr, esc);
    }

    // Offset by graphics origin and current box's origin.
    point += m_job.origin;
    point -= m_job.usersoffset;

    debugLog("handlePut: calling sprite_put reason=%08x point=[%d,%d] plotAction=%08x scale=%08x colTrans=%08x\n",
             reason, point.x, point.y, uint32_t(plotAction),
             uint32_t(uintptr_t(scale)), uint32_t(uintptr_t(colTrans)));

    err = sprite_put(reason, sprite, point, plotAction,
                     scale, colTrans, m_job);

    if (err)
        debugLog("handlePut: sprite_put returned error %08x '%s'\n", err.errnum, err.message());
    else
        debugLog("handlePut: sprite_put returned ok\n");

    return finish(err, esc);
}

VectorReturn InterceptSprite::handleMask(uint32_t reason,
                                        const Sprite::Selector& sprite,
                                        Point<OS::Unit> point,
                                        const Sprite::ScaleFactor* scale)
{
    if (m_job.hasPersistentError())
        return m_job.getPersistentError();

    MyError err;
    ScopedEscapeEnable esc(m_ws.m_escapeState);
    if ((err = esc.enable()) != nullptr)
        return err;

    if ((err = vdu5_flush(m_job)) != nullptr)
        return finish(err, esc);

    uint32_t rgb = 0;
    if (!gcol_lookupbg(Disabled_VDU, &rgb, m_job))
        return finish(nullptr, esc);

    if ((err = colour_setrealrgb(rgb, m_job)) != nullptr)
        return finish(err, esc);

    err = sprite_mask(reason, sprite, point, scale, m_job);

    return finish(err, esc);
}

VectorReturn InterceptSprite::handleSpriteTransformed(uint32_t reason,
                                                      const Sprite::Selector& sprite,
                                                      uint32_t flags,
                                                      const Rect<OS::Unit>* sourceRect,
                                                      Sprite::PlotAction plotAction,
                                                      const uint32_t* matrixOrCoords,
                                                      const ColourTrans::Block* colTrans)
{
    if (m_job.hasPersistentError())
        return m_job.getPersistentError();

    MyError err;
    ScopedEscapeEnable esc(m_ws.m_escapeState);
    if ((err = esc.enable()) != nullptr)
        return err;

    if ((err = vdu5_flush(m_job)) != nullptr)
        return finish(err, esc);

    if (flags & (1u<<0)) {
        const Sprite::Coords* coords = (const Sprite::Coords*)matrixOrCoords;

        err = sprite_plotspritetransformed(reason, sprite, flags, sourceRect,
                                           plotAction, *coords, colTrans, m_job);
    } else {
        const Draw::Matrix* matrix = (const Draw::Matrix*)matrixOrCoords;

        err = sprite_plotspritetransformed(reason, sprite, flags, sourceRect,
                                           plotAction, *matrix, colTrans, m_job);
    }

    return finish(err, esc);
}

VectorReturn InterceptSprite::handleMaskTransformed(uint32_t reason,
                                                    const Sprite::Selector& sprite,
                                                    uint32_t flags,
                                                    const Rect<OS::Unit>* sourceRect,
                                                    Sprite::PlotAction plotAction,
                                                    const uint32_t* matrixOrCoords)
{
    if (m_job.hasPersistentError())
        return m_job.getPersistentError();

    MyError err;
    ScopedEscapeEnable esc(m_ws.m_escapeState);
    if ((err = esc.enable()) != nullptr)
        return err;

    if ((err = vdu5_flush(m_job)) != nullptr)
        return finish(err, esc);

    uint32_t rgb = 0;
    if (!gcol_lookupbg(Disabled_VDU, &rgb, m_job))
        return finish(nullptr, esc);

    if ((err = colour_setrealrgb(rgb, m_job)) != nullptr)
        return finish(err, esc);

    if (flags & (1u<<0)) {
        const Sprite::Coords* srcCoords((const Sprite::Coords*)matrixOrCoords);
        Sprite::Coords coords;

        for (int i = 0; i < 4; i++) {
            Point<Draw::Unit> point((*srcCoords)[i]);
            point += Draw::fromOSUnit(m_job.origin);
            point -= Draw::fromOSUnit(m_job.usersoffset);
            coords.points[i] = point;
        }

        err = sprite_plotmasktransformed(reason, sprite, flags, sourceRect,
                                         plotAction, coords, m_job);
    } else {
        Draw::Matrix matrix = Draw::Matrix::fromRaw6((const int32_t*)matrixOrCoords);
        matrix.e += m_job.origin.dx - m_job.usersoffset.dx;
        matrix.f += m_job.origin.dy - m_job.usersoffset.dy;

        err = sprite_plotmasktransformed(reason, sprite, flags, sourceRect,
                                         plotAction, matrix, m_job);
    }

    return finish(err, esc);
}

// `interceptsprite`
VectorReturn InterceptSprite::intercept(OS::Regs& regs, CoreWS& ws)
{
    if (ws.m_interceptMgr.hasPassthrough(Passthrough_Sprite))
        return VectorReturn::pass();

    if (ws.currentJob() == nullptr)
        return VectorReturn::pass();

    CoreJobWS& job(*ws.currentJob());

    // The assembler treats high reason >= 3, or a low reason outside the table,
    // as table entry 1.  With VectorErrors false, entry 1 is pass-through.
    uint32_t highReason = regs[0] >> 8;
    uint32_t reason = regs[0] & 0xffu;
    if (highReason >= 3)
        return VectorReturn::pass();

    // Maybe the (ARM code's) lookup table is better? Harder to maintain, though.
    if (badReason(reason)) {
        MyError err;

        if (job.hasPersistentError())
            return job.getPersistentError();

        return job.makePersistentError(ws.messages.lookupError(ErrorBlock_PrintCantThisSpriteOp));
    }
// top of print-job SpriteV interceptor, before supportedReason()
debugLog("SpriteV job r0=%08x reason=%u r1=%08x r2=%08x r3=%08x r4=%08x r5=%08x r6=%08x r7=%08x counting=%u\n",
         regs[0], regs[0] & 0xff,
         regs[1], regs[2], regs[3], regs[4],
         regs[5], regs[6], regs[7],
         ws.m_countingPass);

    if (!supportedReason(reason))
        return VectorReturn::pass();

    // Intercept, but do precisely nothing if it is a counting pass.
    if (ws.m_countingPass)
        return VectorReturn::claim();

    InterceptSprite handler(ws, job);

    Sprite::Selector sprite(regs[0],
                            regs.as<const void*>(1),
                            regs.as<const void*>(2));

    switch (reason) {
    case SpriteReason_SelectSprite:
        return handler.handleSelect(regs[0], sprite);

    case SpriteReason_PutSprite:
        // Deal with PutSprite by converting it to PutSpriteScaled.
        return handler.handlePut(regs[0], sprite, job.oldpoint,
                                 regs.as<Sprite::PlotAction>(5), nullptr, nullptr);

    case SpriteReason_PutSpriteUserCoords:
        // Deal with PutSpriteUserCoords by converting it to PutSpriteScaled
        return handler.handlePut(regs[0], sprite, Point<OS::Unit>(regs.as<int32_t>(3), regs.as<int32_t>(4)),
                                 regs.as<Sprite::PlotAction>(5), nullptr, nullptr);

    case SpriteReason_PutSpriteScaled:
        return handler.handlePut(regs[0], sprite, Point<OS::Unit>(regs.as<int32_t>(3), regs.as<int32_t>(4)),
                                 regs.as<Sprite::PlotAction>(5),
                                 regs.as<const Sprite::ScaleFactor*>(6),
                                 regs.as<const ColourTrans::Block*>(7));

    case SpriteReason_PlotMask:
        return handler.handleMask(regs[0], sprite, ws.currentJob()->oldpoint, 
                                  nullptr);

    case SpriteReason_PlotMaskUserCoords:
        return handler.handleMask(regs[0], sprite, Point<OS::Unit>(regs.as<int32_t>(3), regs.as<int32_t>(4)),
                                  nullptr);

    case SpriteReason_PlotMaskScaled:
        return handler.handleMask(regs[0], sprite, Point<OS::Unit>(regs.as<int32_t>(3), regs.as<int32_t>(4)),
                                  regs.as<const Sprite::ScaleFactor*>(6));

    case SpriteReason_PutSpriteTransformed:
        return handler.handleSpriteTransformed(regs[0] & 0xff, sprite, regs[3],
                                               (regs[3] & 1<<1) ? regs.as<const Rect<OS::Unit>*>(4) : nullptr,
                                               regs.as<Sprite::PlotAction>(5),
                                               regs.as<const uint32_t*>(6),
                                               regs.as<const ColourTrans::Block*>(7));

    case SpriteReason_PlotMaskTransformed:
        return handler.handleMaskTransformed(regs[0] & 0xff, sprite, regs[3],
                                             (regs[3] & 1<<1) ? regs.as<const Rect<OS::Unit>*>(4) : nullptr,
                                             regs.as<Sprite::PlotAction>(5),
                                             regs.as<const uint32_t*>(6));

    default: break;
    }

    return VectorReturn::pass();
}
