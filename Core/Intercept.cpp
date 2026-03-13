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
#include "RLib/Sprite.h"

#include "swis.h"

#include <string.h>

#if 0
class AutoPassthrough {
    AutoPassthrough(CoreWS& ws, Passthrough type) : m_ws(ws)
{
        m_start = ws.passthrough;
        ws.passthrough |= type;
    }
    ~AutoPassthrough() { ws.passthrough = m_start; }

#endif

extern const uint32_t WrchV;

static const uint32_t ColourV = 0x22u;
static const uint32_t DrawV = 0x20u;
static const uint32_t SpriteV = 0x1Fu;
static const uint32_t ByteV = 0x06u;

void broadcast_vdu5_changed(CoreWS& ws, uint32_t code);

extern _kernel_oserror* interceptcolour(CoreWS* ws, int* r, int* passOn);
extern _kernel_oserror* interceptdraw(CoreWS& ws, DrawRegs* regs, int* passOn);

static void setScreenParams(uint32_t* rawParams)
{
    rawParams[0] = Sprite::AreaValue_UserPtr + SpriteReason_SwitchOutputToSprite;
    rawParams[1] = 0;
    rawParams[2] = 0;
    rawParams[3] = 1;
}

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
    _kernel_oserror* err = checkpersistenterror(ws);
    if (err != nullptr)
        return VECTOR_ERROR(err);

    err = LookupSingle(ws, ErrorBlock_PrintCantThisSpriteOp);
    if (err != nullptr)
        err = makepersistenterror(ws, err);
    return VECTOR_ERROR(err);
}

static int sprite_finish(CoreWS& ws, _kernel_oserror* err)
{
    _kernel_oserror* escapeErr = disableandcheckescapes(ws);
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
    _kernel_oserror* err = checkpersistenterror(ws);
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
    _kernel_oserror* err = checkpersistenterror(ws);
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
    _kernel_oserror* err = sprite_put(regs->r[0],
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

    _kernel_oserror* err = nullptr;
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

    _kernel_oserror* err = nullptr;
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

static _kernel_oserror* claimVector(uint32_t vector,
                                    void (*entry)(void),
                                    const CoreWS& ws)
{
    return _swix(OS_Claim, _INR(0,2),
                 vector, (void*)entry, ws.modulePrivateWord);
}

static _kernel_oserror* releaseVector(uint32_t vector,
                                      void (*entry)(void),
                                      const CoreWS& ws)
{
    return _swix(OS_Release, _INR(0,2),
                 vector, (void*)entry, ws.modulePrivateWord);
}

void initintercept(CoreWS& ws)
{
    ws.intercepting = 0;
    ws.shouldintercept = (uint8_t)Intercept_All;
    ws.passthrough = 0;
    ws.wimpreportflag = 0;
    setScreenParams(ws.spriteparams);
}

_kernel_oserror* claimMonitorOutput(CoreWS& ws)
{
    return claimVector(SpriteV, monitor_sprite_vector, ws);
}

_kernel_oserror* releaseMonitorOutput(CoreWS& ws)
{
    return releaseVector(SpriteV, monitor_sprite_vector, ws);
}

static _kernel_oserror* changeintercept_common(CoreWS& ws,
                                               uint32_t intercept,
                                               bool recursiveClear)
{
    uint32_t wanted = intercept;
    uint32_t active = ws.intercepting;
    _kernel_oserror* err = nullptr;

    if (wanted != 0u) {
        if (ws.wimpreportflag != 0u || !outputToCurrentJob(ws)) {
            wanted = 0u;
        }
    }

    uint32_t changed = wanted ^ active;
    if (changed == 0u)
        return nullptr;

    if ((changed & Intercept_Wrch) != 0u) {
        if ((wanted & Intercept_Wrch) != 0u) {
            err = claimVector(WrchV, wrch_vector, ws);
            if (err == nullptr)
                broadcast_vdu5_changed(ws, ~0u);
        } else {
            err = releaseVector(WrchV, wrch_vector, ws);
        }
        if (err != nullptr)
            goto fail;
        active ^= Intercept_Wrch;
    }

    if ((changed & Intercept_ColTrans) != 0u) {
        if ((wanted & Intercept_ColTrans) != 0u) {
            err = claimVector(ColourV, colour_vector, ws);
        } else {
            err = releaseVector(ColourV, colour_vector, ws);
        }
        if (err != nullptr)
            goto fail;
        active ^= Intercept_ColTrans;
    }

    if ((changed & Intercept_Draw) != 0u) {
        if ((wanted & Intercept_Draw) != 0u) {
            err = claimVector(DrawV, draw_vector, ws);
        } else {
            err = releaseVector(DrawV, draw_vector, ws);
        }
        if (err != nullptr)
            goto fail;
        active ^= Intercept_Draw;
    }

    if ((changed & Intercept_Sprite) != 0u) {
        if ((wanted & Intercept_Sprite) != 0u) {
            err = claimVector(SpriteV, sprite_vector, ws);
        } else {
            err = releaseVector(SpriteV, sprite_vector, ws);
        }
        if (err != nullptr)
            goto fail;
        active ^= Intercept_Sprite;
    }

    if ((changed & Intercept_Byte) != 0u) {
        if ((wanted & Intercept_Byte) != 0u) {
            err = claimVector(ByteV, byte_vector, ws);
        } else {
            err = releaseVector(ByteV, byte_vector, ws);
        }
        if (err != nullptr)
            goto fail;
        active ^= Intercept_Byte;
    }

    if ((changed & Intercept_Font) != 0u) {
        err = XOS_ServicePrint((wanted & Intercept_Font) != 0u);
        if (err != nullptr)
            goto fail;
        active ^= Intercept_Font;
    }

    if ((changed & Intercept_JPEG) != 0u) {
        err = XJPEG_PDriverIntercept((wanted & Intercept_JPEG) != 0u ? 1u : 0u);
        if (err != nullptr)
            goto fail;
        active ^= Intercept_JPEG;
    }

    ws.intercepting = (uint8_t)active;
    return nullptr;

fail:
    ws.intercepting = (uint8_t)active;
    if (!recursiveClear) {
        ws.shouldintercept = 0;
        (void)changeintercept_common(ws, 0u, true);
    }
    return err;
}

_kernel_oserror* adjustintercept(CoreWS& ws)
{
    return changeintercept_common(ws, ws.shouldintercept, false);
}

_kernel_oserror* changeintercept(CoreWS& ws, uint32_t intercept)
{
    ws.shouldintercept = (uint8_t)intercept;
    return changeintercept_common(ws, intercept, false);
}

int wrch_vector_handler(_kernel_swi_regs* regs, void* pw)
{
    CoreWS& ws = coreWs(pw);

    if ((ws.passthrough & Passthrough_Wrch) != 0u)
        return VECTOR_PASSON;

    _kernel_oserror* err = interceptwrch(ws, (uint8_t)regs->r[0]);
    if (err != nullptr)
        return VECTOR_ERROR(err);

    return VECTOR_CLAIM;
}

int colour_vector_handler(_kernel_swi_regs* regs, void* pw)
{
    CoreWS& ws = coreWs(pw);
    int passOn = 0;
    _kernel_oserror* err = interceptcolour(&ws, (int*)regs, &passOn);

    if (passOn != 0)
        return VECTOR_PASSON;
    if (err != nullptr)
        return VECTOR_ERROR(err);

    return VECTOR_CLAIM;
}

int draw_vector_handler(_kernel_swi_regs* regs, void* pw)
{
    CoreWS& ws = coreWs(pw);
    int passOn = 0;
    _kernel_oserror* err = interceptdraw(ws, (DrawRegs*)regs, &passOn);

    if (passOn != 0)
        return VECTOR_PASSON;
    if (err != nullptr)
        return VECTOR_ERROR(err);

    return VECTOR_CLAIM;
}

int monitor_sprite_vector_handler(_kernel_swi_regs* regs, void* pw)
{
    CoreWS& ws = coreWs(pw);

    if ((ws.passthrough & Passthrough_Sprite) != 0u)
        return VECTOR_PASSON;

    uint32_t reason = regs->r[0] & 0xffu;
    if (reason != SpriteReason_SwitchOutputToSprite
        && reason != SpriteReason_SwitchOutputToMask) {
        return VECTOR_PASSON;
    }

    if (ws.wimpreportflag != 0u)
        return VECTOR_PASSON;

    uint32_t originalR0 = (uint32_t)regs->r[0];
    uint32_t originalR1 = (uint32_t)regs->r[1];
    uint32_t originalR2 = (uint32_t)regs->r[2];
    uint32_t originalR3 = (uint32_t)regs->r[3];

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
    _kernel_oserror* err =
        XOS_CallAVector(SpriteV, &r0, &r1, &r2, &r3, nullptr, nullptr, nullptr, nullptr);
    if (err != nullptr)
        return VECTOR_ERROR(err);

    regs->r[0] = (int)r0;
    regs->r[1] = (int)r1;
    regs->r[2] = (int)r2;
    regs->r[3] = (int)r3;

    ws.spriteparams[0] = originalR0;
    ws.spriteparams[1] = originalR1;
    ws.spriteparams[2] = originalR2;
    ws.spriteparams[3] = originalR3;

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
        if (ws.spriteparams[2] == 0u)
            return VECTOR_PASSON;

        const Sprite::Header* header =
            (const Sprite::Header*)(uintptr_t)ws.spriteparams[2];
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
    _kernel_oserror* err =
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
