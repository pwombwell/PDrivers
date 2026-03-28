#include "cmhg.h"

#include "PDriver.h"
#include "Intercept.h"

#include "ColTrans.h"
#include "Colour.h"
#include "Device.h"
#include "Draw.h"
#include "Error.h"
#include "Job.h"
#include "MsgCode.h"
#include "Workspace.h"
#include "Wrch.h"

#include "RLib/Constants/Sprite.h"
#include "RLib/OS/Sprite.h"

#include "swis.h"

#include <string.h>

VectorReturn::VectorReturn(MyError& error)
{
    m_return = (int)error.toKernelOSError();
}

extern const uint32_t WrchV;

static const uint32_t ColourV = 0x22u;
static const uint32_t DrawV = 0x20u;
static const uint32_t SpriteV = 0x1Fu;
static const uint32_t ByteV = 0x06u;

void broadcast_vdu5_changed(CoreWS& ws, uint32_t code);

extern VectorReturn interceptcolour(CoreWS* ws, int* r);
extern MyError interceptdraw(CoreWS& ws, DrawRegs* regs, int* passOn);

static bool outputToCurrentJob(const CoreWS& ws)
{
    if (ws.currenthandle == 0u || ws.currentws == nullptr)
        return false;

    if (ws.spriteparams[2] == 0u)
        return true;

    return memcmp(ws.spriteparams,
                  &ws.currentws->jobspriteparams,
                  sizeof(uint32_t) * 3u) == 0;
}

static void setDefaultDotPattern(CoreJobWS& jobWS)
{
    memset(jobWS.dottedpattern, 0xAA, sizeof(jobWS.dottedpattern));
    jobWS.dottedlength = 8;
}

static int sprite_bad_operation(CoreWS& ws)
{
    MyError err = checkpersistenterror(ws);
    if (err != nullptr)
        return VECTOR_ERROR(err);

    err = ws.messages.lookupSingle(ErrorBlock_PrintCantThisSpriteOp);
    if (err != nullptr)
        err = makepersistenterror(ws, err);
    return VECTOR_ERROR(err);
}

static int sprite_finish(CoreWS& ws, MyError err)
{
    MyError escapeErr = disableandcheckescapes(ws);
    if (escapeErr != nullptr)
        err = escapeErr;

    if (err != nullptr) {
        err = makepersistenterror(ws, err);
        return VECTOR_ERROR(err);
    }

    return VECTOR_CLAIM;
}

static int sprite_begin(CoreWS& ws)
{
    MyError err = checkpersistenterror(ws);
    if (err != nullptr)
        return VECTOR_ERROR(err);

    err = enableescapes(ws);
    if (err != nullptr)
        return sprite_finish(ws, err);

    err = vdu5_flush(ws);
    if (err != nullptr)
        return sprite_finish(ws, err);

    return VECTOR_CLAIM;
}

static bool sprite_supported_reason(uint32_t reason)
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

static bool sprite_bad_reason(uint32_t reason)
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

static const int32_t* sprite_matrix_or_identity(uint32_t flags,
                                                const int32_t* matrixOrCoords)
{
    static const int32_t kIdentityMatrix[6] = {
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

    return kIdentityMatrix;
}

static int sprite_handle_select(_kernel_swi_regs* regs, CoreWS& ws)
{
    MyError err = checkpersistenterror(ws);
    if (err != nullptr)
        return VECTOR_ERROR(err);

    err = wrch_selectsprite(ws,
                            (const void*)(uintptr_t)regs->r[1],
                            (const void*)(uintptr_t)regs->r[2]);
    if (err != nullptr) {
        err = makepersistenterror(ws, err);
        return VECTOR_ERROR(err);
    }

    return VECTOR_CLAIM;
}

static int sprite_handle_put(_kernel_swi_regs* regs,
                             CoreWS& ws,
                             int32_t x,
                             int32_t y,
                             const int32_t* scale)
{
    int result = sprite_begin(ws);
    if (result != VECTOR_CLAIM)
        return result;

    Sprite::Selector sprite(regs->r[0],
                            (const void*)(uintptr_t)regs->r[1],
                            (const void*)(uintptr_t)regs->r[2]);
    MyError err = sprite_put(regs->r[0],
                                      sprite,
                                      x,
                                      y,
                                      regs->r[5],
                                      scale,
                                      (const ColourTrans::Block*)(intptr_t)regs->r[7],
                                      (int32_t)ws.currenthandle,
                                      ws);
    return sprite_finish(ws, err);
}

static int sprite_handle_mask(_kernel_swi_regs* regs,
                              CoreWS& ws,
                              int32_t x,
                              int32_t y,
                              const int32_t* scale)
{
    int result = sprite_begin(ws);
    if (result != VECTOR_CLAIM)
        return result;

    MyError err = nullptr;
    uint32_t rgb = 0;
    if (!gcol_lookupbg(disabled_vdu, &rgb, *ws.currentws)) {
        return sprite_finish(ws, nullptr);
    }

    err = colour_setrealrgb(rgb, ws);
    if (err != nullptr)
        return sprite_finish(ws, err);

    Sprite::Selector sprite(regs->r[0],
                            (const void*)(uintptr_t)regs->r[1],
                            (const void*)(uintptr_t)regs->r[2]);
    err = sprite_mask(regs->r[0],
                      sprite,
                      x,
                      y,
                      regs->r[5],
                      scale,
                      (const ColourTrans::Block*)(intptr_t)regs->r[7],
                      (int32_t)ws.currenthandle,
                      ws);
    return sprite_finish(ws, err);
}

static int sprite_handle_transformed(_kernel_swi_regs* regs, CoreWS& ws)
{
    int result = sprite_begin(ws);
    if (result != VECTOR_CLAIM)
        return result;

    MyError err;
    uint32_t reason = regs->r[0] & 0xffu;
    uint32_t flags = regs->r[3];
    const int32_t* sourceRect = (flags & (1u << 1)) != 0u
        ? (const int32_t*)(uintptr_t)regs->r[4]
        : nullptr;
    const int32_t* matrixOrCoords =
        sprite_matrix_or_identity(flags, (const int32_t*)(uintptr_t)regs->r[6]);

    Sprite::Selector sprite(regs->r[0],
                            (const void*)(uintptr_t)regs->r[1],
                            (const void*)(uintptr_t)regs->r[2]);

    if (reason == SpriteReason_PlotMaskTransformed) {
        uint32_t rgb = 0;
        if (!gcol_lookupbg(disabled_vdu, &rgb, *ws.currentws)) {
            return sprite_finish(ws, nullptr);
        }

        err = colour_setrealrgb(rgb, ws);
        if (err != nullptr)
            return sprite_finish(ws, err);

        err = sprite_plotmasktransformed(regs->r[0],
                                         sprite,
                                         flags,
                                         sourceRect,
                                         regs->r[5],
                                         matrixOrCoords,
                                         (const ColourTrans::Block*)(intptr_t)regs->r[7],
                                         ws);
    } else {
        err = sprite_plotspritetransformed(regs->r[0],
                                           sprite,
                                           flags,
                                           sourceRect,
                                           regs->r[5],
                                           matrixOrCoords,
                                           (const ColourTrans::Block*)(intptr_t)regs->r[7],
                                           ws);
    }

    return sprite_finish(ws, err);
}

static MyError claimVector(uint32_t vector,
                                    void (*entry)(void),
                                    const CoreWS& ws)
{
    return _swix(OS_Claim, _INR(0,2),
                 vector, (void*)entry, ws.modulePrivateWord);
}

static MyError releaseVector(uint32_t vector,
                                      void (*entry)(void),
                                      const CoreWS& ws)
{
    return _swix(OS_Release, _INR(0,2),
                 vector, (void*)entry, ws.modulePrivateWord);
}

// move to ModuleEntry.cpp (originally from Header.s)
MyError claimMonitorOutput(CoreWS& ws)
{
    return claimVector(SpriteV, monitor_sprite_vector, ws);
}

MyError releaseMonitorOutput(CoreWS& ws)
{
    return releaseVector(SpriteV, monitor_sprite_vector, ws);
}


int wrch_vector_handler(_kernel_swi_regs* regs, void* pw)
{
    CoreWS& ws = coreWs(pw);

    if ((ws.passthrough & Passthrough_Wrch) != 0u)
        return VECTOR_PASSON;

    MyError err = interceptwrch(ws, (uint8_t)regs->r[0]);
    if (err != nullptr)
        return VECTOR_ERROR(err);

    return VECTOR_CLAIM;
}

int colour_vector_handler(_kernel_swi_regs* kRegs, void* pw)
{
    InterceptorBase::Regs regs(kRegs);

    return InterceptColTrans::intercept(regs, coreWs(pw)).toCMHG();
}

int draw_vector_handler(_kernel_swi_regs* regs, void* pw)
{
    return interceptdraw((int*)regs).toCMHG();
}

int monitor_sprite_vector_handler(_kernel_swi_regs* regs, void* pw)
{
    CoreWS& ws = coreWs(pw);

    if (!!(ws.passthrough & Passthrough_Sprite))
        return VECTOR_PASSON;

    uint32_t reason = regs->r[0] & 0xff;
    if (reason != SpriteReason_SwitchOutputToSprite &&
        reason != SpriteReason_SwitchOutputToMask)
    {
        return VECTOR_PASSON;
    }

    if (ws.wimpReportFlag)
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
    AutoPassthrough passthrough(ws, Passthrough_Sprite);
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
 
    err = adjustintercept(ws);
    if (err != nullptr)
        return VECTOR_ERROR(err);

    return VECTOR_CLAIM;
}

int sprite_vector_handler(_kernel_swi_regs* regs, void* pw)
{
    CoreWS& ws = coreWs(pw);

    if ((ws.passthrough & Passthrough_Sprite) != 0u)
        return VECTOR_PASSON;

    if (ws.currentws == nullptr)
        return VECTOR_PASSON;

    uint32_t highReason = regs->r[0] >> 8;
    if (highReason >= 3u)
        return VECTOR_PASSON;

    uint32_t reason = regs->r[0] & 0xffu;
    if (!sprite_supported_reason(reason)) {
        if (sprite_bad_reason(reason))
            return sprite_bad_operation(ws);
        return VECTOR_PASSON;
    }

    if (ws.counting_pass != 0u)
        return VECTOR_CLAIM;

    switch (reason) {
    case SpriteReason_SelectSprite:
        if (regs->r[0] >= 0x100u)
            return VECTOR_PASSON;
        return sprite_handle_select(regs, ws);

    case SpriteReason_PutSprite:
        return sprite_handle_put(regs,
                                 ws,
                                 ws.currentws->oldpoint[0],
                                 ws.currentws->oldpoint[1],
                                 (const int32_t*)-1);

    case SpriteReason_PutSpriteUserCoords:
    case SpriteReason_PutSpriteScaled:
        return sprite_handle_put(regs,
                                 ws,
                                 (int32_t)regs->r[3],
                                 (int32_t)regs->r[4],
                                 reason == SpriteReason_PutSpriteScaled
                                     ? (const int32_t*)(uintptr_t)regs->r[6]
                                     : (const int32_t*)-1);

    case SpriteReason_PlotMask:
        return sprite_handle_mask(regs,
                                  ws,
                                  ws.currentws->oldpoint[0],
                                  ws.currentws->oldpoint[1],
                                  (const int32_t*)-1);

    case SpriteReason_PlotMaskUserCoords:
    case SpriteReason_PlotMaskScaled:
        return sprite_handle_mask(regs,
                                  ws,
                                  (int32_t)regs->r[3],
                                  (int32_t)regs->r[4],
                                  reason == SpriteReason_PlotMaskScaled
                                      ? (const int32_t*)(uintptr_t)regs->r[6]
                                      : (const int32_t*)-1);

    case SpriteReason_PlotMaskTransformed:
    case SpriteReason_PutSpriteTransformed:
        return sprite_handle_transformed(regs, ws);

    default:
        return VECTOR_PASSON;
    }
}

int byte_vector_handler(_kernel_swi_regs* regs, void* pw)
{
    CoreWS& ws = coreWs(pw);

    if ((ws.passthrough & Passthrough_Byte) != 0u)
        return VECTOR_PASSON;

    uint32_t reason = regs->r[0] & 0xffu;
    if (reason != 0xDAu && reason != 0xA3u && reason != 0x87u)
        return VECTOR_PASSON;

    if (ws.counting_pass != 0u)
        return VECTOR_CLAIM;

    if (reason == 0x87u) {
        if (ws.spriteparams.u.s.id == nullptr)
            return VECTOR_PASSON;

        const Sprite::Header* header =
            (const Sprite::Header*)ws.spriteparams.u.s.id;
        regs->r[1] = 0;
        regs->r[2] = Sprite::HeaderView(header).mode().toNumber();
        return VECTOR_CLAIM;
    }

    if (ws.currentws == nullptr)
        return VECTOR_PASSON;

    if (reason == 0xA3u) {
        uint32_t length = regs->r[2] & 0xffu;
        if ((regs->r[1] & 0xffu) != 0xF2u || length > 64u)
            return VECTOR_PASSON;

        ws.currentws->dottedlength = (uint8_t)length;
        if (length == 0u)
            setDefaultDotPattern(*ws.currentws);
        return VECTOR_CLAIM;
    }

    uint32_t r0 = 0xDAu;
    uint32_t r1 = 0u;
    uint32_t r2 = 255u;
    AutoPassthrough passthrough(ws, Passthrough_Byte);
    (void)passthrough;
    MyError err =
        XOS_CallAVector(ByteV, &r0, &r1, &r2, nullptr, nullptr, nullptr, nullptr, nullptr);
    if (err != nullptr)
        return VECTOR_ERROR(err);

    uint32_t oldQueuePos = ws.currentws->wrch().queuePos();
    uint32_t negativeQueuePos = 0u - oldQueuePos;
    uint32_t newQueuePos = ((regs->r[2] & negativeQueuePos) ^ regs->r[1]);
    newQueuePos = 0u - newQueuePos;
    ws.currentws->wrch().setQueuePos((uint8_t)newQueuePos);
    regs->r[1] = negativeQueuePos & 0xffu;
    regs->r[2] = r2;
    return VECTOR_CLAIM;
}

void broadcast_vdu5_changed(CoreWS& ws, uint32_t code)
{
    uint32_t savedHandle = ws.currenthandle;
    CoreJobWS* savedWs = ws.currentws;
    CoreJobWS* jobWS = ws.printjoblist;

    while (jobWS != nullptr) {
        ws.currentws = jobWS;
        ws.currenthandle = jobWS->jobhandle;
        vdu5_changed(ws, code);
        jobWS = jobWS->joblink;
    }

    ws.currenthandle = savedHandle;
    ws.currentws = savedWs;
}

// Interceptor ----------------------------------------------------------------
void Interceptor::init()
{
    m_intercepting = Intercept_None;
    m_shouldIntercept = Intercept_All;
    m_passthrough = Passthrough_None;
    m_wimpReportFlag = false;

    ws.spriteparams.setToScreen();
}

MyError Interceptor::adjust(MyError errIn)
{
    return change(errIn, m_shouldIntercept, false);
}

MyError Interceptor::change(MyError errIn, Intercept wanted)
{
    m_shouldIntercept = wanted;

    return change(errIn, wanted, false);
}

MyError Interceptor::change(MyError errIn, Intercept wanted, bool recursed)
{
    MyError err;
    Intercept active = m_intercepting;

    if (wanted != Intercept_None) {
        if (m_wimpReportFlag || !outputToCurrentJob(ws)) {
            wanted = Intercept_None;
        }
    }

    Intercept changed = wanted ^ active;
    if (changed == Intercept_None)
        return nullptr;

    if (!!(changed & Intercept_Wrch)) {
        if (!!(wanted & Intercept_Wrch)) {
            err = claimVector(WrchV, wrch_vector, ws);
            if (err == nullptr)
                broadcast_vdu5_changed(ws, 0);
        } else {
            err = releaseVector(WrchV, wrch_vector, ws);
        }
        if (err != nullptr)
            goto fail;
        active ^= Intercept_Wrch;
    }

    if (!!(changed & Intercept_ColTrans)) {
        if (!!(wanted & Intercept_ColTrans)) {
            err = claimVector(ColourV, colour_vector, ws);
        } else {
            err = releaseVector(ColourV, colour_vector, ws);
        }
        if (err != nullptr)
            goto fail;
        active ^= Intercept_ColTrans;
    }

    if (!!(changed & Intercept_Draw)) {
        if (!!(wanted & Intercept_Draw)) {
            err = claimVector(DrawV, draw_vector, ws);
        } else {
            err = releaseVector(DrawV, draw_vector, ws);
        }
        if (err != nullptr)
            goto fail;
        active ^= Intercept_Draw;
    }

    if (!!(changed & Intercept_Sprite)) {
        if (!!(wanted & Intercept_Sprite)) {
            err = claimVector(SpriteV, sprite_vector, ws);
        } else {
            err = releaseVector(SpriteV, sprite_vector, ws);
        }
        if (err != nullptr)
            goto fail;
        active ^= Intercept_Sprite;
    }

    if (!!(changed & Intercept_Byte)) {
        if (!!(wanted & Intercept_Byte)) {
            err = claimVector(ByteV, byte_vector, ws);
        } else {
            err = releaseVector(ByteV, byte_vector, ws);
        }
        if (err != nullptr)
            goto fail;
        active ^= Intercept_Byte;
    }

    if (!!(changed & Intercept_Font)) {
        err = XOS_ServicePrint(!!(wanted & Intercept_Font));
        if (err != nullptr)
            goto fail;
        active ^= Intercept_Font;
    }

    if (!!(changed & Intercept_JPEG)) {
        err = XJPEG_PDriverIntercept(!!(wanted & Intercept_JPEG) ? 1 : 0);
        if (err != nullptr)
            goto fail;
        active ^= Intercept_JPEG;
    }

    m_intercepting = active;
    return nullptr;

fail:
    m_intercepting = active;

    if (!recursed) {
        // Try to clear intercepts if this is not a recursive call. Note err
        // is set, so it is preserved.
        m_shouldIntercept = Intercept_None;

        (void)change(err, Intercept_None, true);
    }

    return err;
}
