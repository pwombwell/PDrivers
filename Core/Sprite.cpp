#include "PDriver.h"
#include "Sprite.h"

#include "cmhg.h"

#include "Common/DeviceTyped.h"

#include "Colour.h"
#include "Constants.h"
#include "Device.h"
#include "Job.h"
#include "MsgCode.h"
#include "Workspace.h"
#include "Wrch.h"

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

    case SpriteReason_ScreenSave:
    case SpriteReason_ScreenLoad:
    case SpriteReason_GetSprite:
    case SpriteReason_GetSpriteUserCoords:
    case SpriteReason_PutSpriteGreyScaled:
        return false;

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

const int32_t* InterceptSprite::matrixOrIdentity(uint32_t flags,
                                                 const int32_t* matrixOrCoords)
{
    static const int32_t k_identityMatrix[6] = {
        0x10000,
        0,
        0,
        0x10000,
        0,
        0
    };

    if ((flags & 1u) != 0u)
        return matrixOrCoords;

    if (matrixOrCoords != nullptr)
        return matrixOrCoords;

    return k_identityMatrix;
}

int InterceptSprite::badOperation()
{
    MyError err = m_job.checkPersistentError();
    if (err != nullptr)
        return VECTOR_ERROR(err);

    err = m_ws.messages.lookupSingle(ErrorBlock_PrintCantThisSpriteOp);
    if (err != nullptr)
        err = m_job.makePersistentError(err, m_ws);
    return VECTOR_ERROR(err);
}

int InterceptSprite::finish(MyError err)
{
    MyError escapeErr = m_ws.m_escapeState.disableAndCheck();
    if (escapeErr != nullptr)
        err = escapeErr;

    if (err != nullptr) {
        err = m_job.makePersistentError(err, m_ws);
        return VECTOR_ERROR(err);
    }

    return VECTOR_CLAIM;
}

int InterceptSprite::begin()
{
    MyError err = m_job.checkPersistentError();
    if (err != nullptr)
        return VECTOR_ERROR(err);

    err = m_ws.m_escapeState.enable();
    if (err != nullptr)
        return finish(err);

    err = vdu5_flush(m_ws);
    if (err != nullptr)
        return finish(err);

    return VECTOR_CLAIM;
}

int InterceptSprite::handleSelect(_kernel_swi_regs* regs)
{
    MyError err = m_job.checkPersistentError();
    if (err != nullptr)
        return VECTOR_ERROR(err);

    err = wrch_selectsprite(m_ws,
                            (const void*)(uintptr_t)regs->r[1],
                            (const void*)(uintptr_t)regs->r[2]);
    if (err != nullptr) {
        err = m_job.makePersistentError(err, m_ws);
        return VECTOR_ERROR(err);
    }

    return VECTOR_CLAIM;
}

int InterceptSprite::handlePut(_kernel_swi_regs* regs,
                               int32_t x,
                               int32_t y,
                               const int32_t* scale)
{
    int result = begin();
    if (result != VECTOR_CLAIM)
        return result;

    Sprite::Selector sprite(regs->r[0],
                            (const void*)(uintptr_t)regs->r[1],
                            (const void*)(uintptr_t)regs->r[2]);
    Point<OS::Unit> point(x, y);
    MyError err = sprite_put(regs->r[0],
                             sprite,
                             point,
                             regs->r[5],
                             scale,
                             (const ColourTrans::Block*)(intptr_t)regs->r[7],
                             (int32_t)m_ws.currenthandle,
                             m_ws);
    return finish(err);
}

int InterceptSprite::handleMask(_kernel_swi_regs* regs,
                                int32_t x,
                                int32_t y,
                                const int32_t* scale)
{
    int result = begin();
    if (result != VECTOR_CLAIM)
        return result;

    uint32_t rgb = 0;
    if (!gcol_lookupbg(Disabled_VDU, &rgb, *m_ws.currentws))
        return finish(nullptr);

    MyError err = colour_setrealrgb(rgb, m_ws);
    if (err != nullptr)
        return finish(err);

    Sprite::Selector sprite(regs->r[0],
                            (const void*)(uintptr_t)regs->r[1],
                            (const void*)(uintptr_t)regs->r[2]);
    Point<OS::Unit> point(x, y);
    err = sprite_mask(regs->r[0],
                      sprite,
                      point,
                      regs->r[5],
                      scale,
                      (const ColourTrans::Block*)(intptr_t)regs->r[7],
                      (int32_t)m_ws.currenthandle,
                      m_ws);
    return finish(err);
}

int InterceptSprite::handleTransformed(_kernel_swi_regs* regs)
{
    int result = begin();
    if (result != VECTOR_CLAIM)
        return result;

    uint32_t reason = regs->r[0] & 0xffu;
    uint32_t flags = regs->r[3];
    const int32_t* sourceRect = (flags & (1u << 1)) != 0u
        ? (const int32_t*)(uintptr_t)regs->r[4]
        : nullptr;
    const int32_t* matrixOrCoords =
        matrixOrIdentity(flags, (const int32_t*)(uintptr_t)regs->r[6]);

    Sprite::Selector sprite(regs->r[0],
                            (const void*)(uintptr_t)regs->r[1],
                            (const void*)(uintptr_t)regs->r[2]);

    MyError err;
    if (reason == SpriteReason_PlotMaskTransformed) {
        uint32_t rgb = 0;
        if (!gcol_lookupbg(Disabled_VDU, &rgb, *m_ws.currentws))
            return finish(nullptr);

        err = colour_setrealrgb(rgb, m_ws);
        if (err != nullptr)
            return finish(err);

        err = sprite_plotmasktransformed(regs->r[0],
                                         sprite,
                                         flags,
                                         sourceRect,
                                         regs->r[5],
                                         matrixOrCoords,
                                         (const ColourTrans::Block*)(intptr_t)regs->r[7],
                                         m_ws);
    } else {
        err = sprite_plotspritetransformed(regs->r[0],
                                           sprite,
                                           flags,
                                           sourceRect,
                                           regs->r[5],
                                           matrixOrCoords,
                                           (const ColourTrans::Block*)(intptr_t)regs->r[7],
                                           m_ws);
    }

    return finish(err);
}

int InterceptSprite::monitor(_kernel_swi_regs* regs, CoreWS& ws)
{
    if (ws.m_interceptor.hasPassthrough(Passthrough_Sprite))
        return VECTOR_PASSON;

    uint32_t reason = regs->r[0] & 0xffu;
    if (reason != SpriteReason_SwitchOutputToSprite &&
        reason != SpriteReason_SwitchOutputToMask)
    {
        return VECTOR_PASSON;
    }

    if (ws.m_interceptor.hasWimpReportError())
        return VECTOR_PASSON;

    Sprite::VDUContext original(regs->r[0], regs->r[1], regs->r[2], regs->r[3]);

    if (ws.currenthandle != 0u && ws.currentws != nullptr && regs->r[2] == 0) {
        const Sprite::VDUContext& jobSpriteParams = ws.currentws->jobspriteparams;
        regs->r[0] = (int)jobSpriteParams.rawWord(0);
        regs->r[1] = (int)jobSpriteParams.rawWord(1);
        regs->r[2] = (int)jobSpriteParams.rawWord(2);
        regs->r[3] = (int)jobSpriteParams.rawWord(3);
    }

    uint32_t r0 = (uint32_t)regs->r[0];
    uint32_t r1 = (uint32_t)regs->r[1];
    uint32_t r2 = (uint32_t)regs->r[2];
    uint32_t r3 = (uint32_t)regs->r[3];
    AutoPassthrough passthrough(ws.m_interceptor, Passthrough_Sprite);
    (void)passthrough;
    MyError err =
        XOS_CallAVector(SpriteV, &r0, &r1, &r2, &r3, nullptr, nullptr, nullptr, nullptr);
    if (err != nullptr)
        return VECTOR_ERROR(err);

    regs->r[0] = (int)r0;
    regs->r[1] = (int)r1;
    regs->r[2] = (int)r2;
    regs->r[3] = (int)r3;

    ws.spriteparams = original;

    err = ws.m_interceptor.adjust(nullptr);
    if (err != nullptr)
        return VECTOR_ERROR(err);

    return VECTOR_CLAIM;
}

int InterceptSprite::intercept(_kernel_swi_regs* regs, CoreWS& ws)
{
    if (ws.m_interceptor.hasPassthrough(Passthrough_Sprite))
        return VECTOR_PASSON;

    if (ws.currentws == nullptr)
        return VECTOR_PASSON;

    uint32_t highReason = regs->r[0] >> 8;
    if (highReason >= 3u)
        return VECTOR_PASSON;

    uint32_t reason = regs->r[0] & 0xffu;
    if (!supportedReason(reason)) {
        if (badReason(reason)) {
            InterceptSprite sprite(ws, *ws.currentws);
            return sprite.badOperation();
        }
        return VECTOR_PASSON;
    }

    if (ws.counting_pass != 0u)
        return VECTOR_CLAIM;

    InterceptSprite sprite(ws, *ws.currentws);

    switch (reason) {
    case SpriteReason_SelectSprite:
        if (regs->r[0] >= 0x100u)
            return VECTOR_PASSON;
        return sprite.handleSelect(regs);

    case SpriteReason_PutSprite:
        return sprite.handlePut(regs,
                                ws.currentws->oldpoint.x.raw(),
                                ws.currentws->oldpoint.y.raw(),
                                (const int32_t*)-1);

    case SpriteReason_PutSpriteUserCoords:
    case SpriteReason_PutSpriteScaled:
        return sprite.handlePut(regs,
                                (int32_t)regs->r[3],
                                (int32_t)regs->r[4],
                                reason == SpriteReason_PutSpriteScaled
                                    ? (const int32_t*)(uintptr_t)regs->r[6]
                                    : (const int32_t*)-1);

    case SpriteReason_PlotMask:
        return sprite.handleMask(regs,
                                 ws.currentws->oldpoint.x.raw(),
                                 ws.currentws->oldpoint.y.raw(),
                                 (const int32_t*)-1);

    case SpriteReason_PlotMaskUserCoords:
    case SpriteReason_PlotMaskScaled:
        return sprite.handleMask(regs,
                                 (int32_t)regs->r[3],
                                 (int32_t)regs->r[4],
                                 reason == SpriteReason_PlotMaskScaled
                                     ? (const int32_t*)(uintptr_t)regs->r[6]
                                     : (const int32_t*)-1);

    case SpriteReason_PlotMaskTransformed:
    case SpriteReason_PutSpriteTransformed:
        return sprite.handleTransformed(regs);

    default:
        return VECTOR_PASSON;
    }
}

int monitor_sprite_vector_handler(_kernel_swi_regs* regs, void* pw)
{
    return InterceptSprite::monitor(regs, coreWs(pw));
}

int sprite_vector_handler(_kernel_swi_regs* regs, void* pw)
{
    return InterceptSprite::intercept(regs, coreWs(pw));
}
