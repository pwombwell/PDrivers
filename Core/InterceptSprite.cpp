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

VectorReturn InterceptSprite::finish(MyError err)
{
    MyError escapeErr = m_ws.m_escapeState.disableAndCheck();
    if (escapeErr != nullptr)
        err = escapeErr;

    if (err != nullptr) {
        err = m_job.makePersistentError(err);
        return err;
    }

    return VectorReturn::claim();
}

VectorReturn InterceptSprite::begin()
{
    MyError err = m_job.checkPersistentError();
    if (err != nullptr)
        return err;

    err = m_ws.m_escapeState.enable();
    if (err != nullptr)
        return finish(err);

    err = vdu5_flush(m_job);
    if (err != nullptr)
        return finish(err);

    return VectorReturn::claim();
}

// `intsprite_selectsprite`
// Deal with SelectSprite by allowing it through if R0 >= &100, and telling
// the VDU interception code to select the sprite if R0 < &100.
VectorReturn InterceptSprite::handleSelect(OS::Regs& regs)
{
    if (regs[0] >= 0x100)
        return VectorReturn::pass();

    MyError err = m_job.checkPersistentError();
    if (err != nullptr)
        return err;

    Sprite::Selector sprite(regs[0],
                            (const void*)uintptr_t(regs[1]),
                            (const void*)uintptr_t(regs[2]));

    if ((err = wrch_selectsprite(sprite, m_job)) != nullptr)
        return m_job.makePersistentError(err);

    return VectorReturn::claim();
}

// `intsprite_scaledput`
VectorReturn InterceptSprite::handlePut(uint32_t reason,
                                        const Sprite::Selector& sprite,
                                        Point<OS::Unit> point,
                                        OS::GCOLAction gcolAction,
                                        const Sprite::ScaleFactor* scale,
                                        const ColourTrans::Block* colTrans)
{
    VectorReturn result = begin();
    if (!result.isClaim())
        return result;

    // Preserving bits 4,5 of R5 ("use palette","wide table" flags),
    // reduce the GCOL action to the range 0-15, then ignore calls
    // that specify a non-overwrite action.
    // gcolAction &= OS::GCOLAction(63); // Norcroft no like (namespace?).
    gcolAction = OS::GCOLAction(gcolAction & OS::GCOLAction(63));
    if ((gcolAction & OS::GCOLAction_Mask) != OS::GCOLAction_OR_NOT)
        return finish(nullptr);

    // Offset by graphics origin and current box's origin.
    point += m_job.origin;
    point -= m_job.usersoffset;

    MyError err = sprite_put(reason, sprite, point, gcolAction,
                             scale, colTrans, m_job);

    return finish(err);
}

VectorReturn InterceptSprite::handleMask(uint32_t reason,
                                        const Sprite::Selector& sprite,
                                        Point<OS::Unit> point,
                                        const Sprite::ScaleFactor* scale)
{
    VectorReturn result = begin();
    if (!result.isClaim())
        return result;

    uint32_t rgb = 0;
    if (!gcol_lookupbg(Disabled_VDU, &rgb, m_job))
        return finish(nullptr);

    MyError err = colour_setrealrgb(rgb, m_job);
    if (err != nullptr)
        return finish(err);

    err = sprite_mask(reason, sprite, point, scale, m_job);

    return finish(err);
}

VectorReturn InterceptSprite::handleSpriteTransformed(uint32_t reason,
                                                      const Sprite::Selector& sprite,
                                                      uint32_t flags,
                                                      const Rect<OS::Unit>* sourceRect,
                                                      OS::GCOLAction gcolAction,
                                                      const uint32_t* matrixOrCoords,
                                                      const ColourTrans::Block* colTrans)
{
    VectorReturn result = begin();
    if (!result.isClaim())
        return result;

    MyError err;

    if (flags & (1u<<0)) {
        const Sprite::Coords* coords = (const Sprite::Coords*)matrixOrCoords;

        err = sprite_plotspritetransformed(reason, sprite, flags, sourceRect,
                                           gcolAction, *coords, colTrans, m_job);
    } else {
        const Draw::Matrix* matrix = (const Draw::Matrix*)matrixOrCoords;

        err = sprite_plotspritetransformed(reason, sprite, flags, sourceRect,
                                           gcolAction, *matrix, colTrans, m_job);
    }

    return finish(err);
}

VectorReturn InterceptSprite::handleMaskTransformed(uint32_t reason,
                                                    const Sprite::Selector& sprite,
                                                    uint32_t flags,
                                                    const Rect<OS::Unit>* sourceRect,
                                                    OS::GCOLAction gcolAction,
                                                    const uint32_t* matrixOrCoords)
{
    VectorReturn result = begin();
    if (!result.isClaim())
        return result;

    MyError err;

    uint32_t rgb = 0;
    if (!gcol_lookupbg(Disabled_VDU, &rgb, m_job))
        return finish(nullptr);

    if ((err = colour_setrealrgb(rgb, m_job)) != nullptr)
        return finish(err);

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
                                         gcolAction, coords, m_job);
    } else {
        Draw::Matrix matrix = Draw::Matrix::fromRaw6((const int32_t*)matrixOrCoords);
        matrix.e += m_job.origin.dx - m_job.usersoffset.dx;
        matrix.f += m_job.origin.dy - m_job.usersoffset.dy;

        err = sprite_plotmasktransformed(reason, sprite, flags, sourceRect,
                                         gcolAction, matrix, m_job);
    }

    return finish(err);
}

// `interceptsprite`
VectorReturn InterceptSprite::intercept(OS::Regs regs, CoreWS& ws)
{
    if (ws.m_interceptMgr.hasPassthrough(Passthrough_Sprite))
        return VectorReturn::pass();

    if (ws.currentJob() == nullptr)
        return VectorReturn::pass();

    CoreJobWS& job(*ws.currentJob());

    uint32_t highReason = regs[0] >> 8;
    if (highReason >= 3u)
        return VectorReturn::pass();

    uint32_t reason = regs[0] & 0xffu;
    
    // Maybe the (ARM code's) lookup table is better? Harder to maintain, though.
    if (badReason(reason)) {
        MyError err;

        if ((err = job.checkPersistentError()) != nullptr)
            return err;

        if ((err = ws.messages.lookupError(ErrorBlock_PrintCantThisSpriteOp)) != nullptr)
            err = job.makePersistentError(err);

        return err;
    }

    if (!supportedReason(reason))
        return VectorReturn::pass();

    if (!ws.m_countingPass)
        return VectorReturn::claim();

    InterceptSprite handler(ws, job);

    Sprite::Selector sprite(regs[0],
                            (const void*)(uintptr_t)regs[1],
                            (const void*)(uintptr_t)regs[2]);

    switch (reason) {
    case SpriteReason_SelectSprite:
        return handler.handleSelect(regs);

    case SpriteReason_PutSprite:
        // Deal with PutSprite by converting it to PutSpriteScaled.
        return handler.handlePut(regs[0], sprite, job.oldpoint,
                                   OS::GCOLAction(regs[5]), nullptr, nullptr);

    case SpriteReason_PutSpriteUserCoords:
        // Deal with PutSpriteUserCoords by converting it to PutSpriteScaled
        return handler.handlePut(regs[0], sprite, Point<OS::Unit>(regs[3], regs[4]),
                                   OS::GCOLAction(regs[5]), nullptr, nullptr);

    case SpriteReason_PutSpriteScaled:
        return handler.handlePut(regs[0], sprite, Point<OS::Unit>(regs[3], regs[4]),
                                   OS::GCOLAction(regs[5]),
                                   (const Sprite::ScaleFactor*)(int32_t(regs[6]) <= 0 ? 0 : regs[6]),
                                   (const ColourTrans::Block*)(int32_t(regs[7]) <= 0 ? 0 : regs[7]));

    case SpriteReason_PlotMask:
        return handler.handleMask(regs[0], sprite, ws.currentJob()->oldpoint, 
                                    nullptr);

    case SpriteReason_PlotMaskUserCoords:
        return handler.handleMask(regs[0], sprite, Point<OS::Unit>(regs[3], regs[4]),
                                    nullptr);

    case SpriteReason_PlotMaskScaled:
        return handler.handleMask(regs[0], sprite, Point<OS::Unit>(regs[3], regs[4]),
                                    (const Sprite::ScaleFactor*)(int32_t(regs[6]) <= 0 ? 0 : regs[6]));

    case SpriteReason_PutSpriteTransformed:
        return handler.handleSpriteTransformed(regs[0] & 0xff, sprite, regs[3],
                                                (const Rect<OS::Unit>*)(regs[3] & (1u<<1) ? regs[4] : 0),
                                                 OS::GCOLAction(regs[5]),
                                                 (const uint32_t*)uintptr_t(regs[6]),
                                                 (const ColourTrans::Block*)uintptr_t(regs[7]));

    case SpriteReason_PlotMaskTransformed:
        return handler.handleMaskTransformed(regs[0] & 0xff, sprite, regs[3],
                                               (const Rect<OS::Unit>*)(regs[3] & (1u<<1) ? regs[4] : 0),
                                               OS::GCOLAction(regs[5]),
                                               (const uint32_t*)uintptr_t(regs[6]));

    default:
        return VectorReturn::pass();
    }
}

// cmhg entry point.
int sprite_vector_handler(_kernel_swi_regs* regs, void* pw)
{
    return InterceptSprite::intercept(OS::Regs(regs), CoreWS::instance()).toCMHG();
}
