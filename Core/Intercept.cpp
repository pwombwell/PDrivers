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
#include "Sprite.h"
#include "Workspace.h"
#include "Wrch.h"

#include "swis.h"

#include <string.h>

extern const uint32_t WrchV;

static const uint32_t ColourV = 0x22u;
static const uint32_t DrawV = 0x20u;
static const uint32_t SpriteV = 0x1Fu;
static const uint32_t ByteV = 0x06u;

void broadcast_vdu5_changed(CoreWS& ws, uint32_t code);

extern VectorReturn interceptcolour(CoreWS* ws, int* r);

static bool outputToCurrentJob(const CoreWS& ws)
{
    if (ws.currenthandle == 0u || ws.currentws == nullptr)
        return false;

    if (ws.spriteparams.rawWord(2) == 0u)
        return true;

    return ws.spriteparams.rawWord(0) == ws.currentws->jobspriteparams.rawWord(0) &&
           ws.spriteparams.rawWord(1) == ws.currentws->jobspriteparams.rawWord(1) &&
           ws.spriteparams.rawWord(2) == ws.currentws->jobspriteparams.rawWord(2);
}

static void setDefaultDotPattern(CoreJobWS& jobWS)
{
    memset(jobWS.dottedpattern, 0xAA, sizeof(jobWS.dottedpattern));
    jobWS.dottedlength = 8;
}

static MyError claimVector(uint32_t vector,
                                    void (*entry)(void),
                                    const CoreWS& ws)
{
    return _swix(OS_Claim, _INR(0,2),
                 vector, entry, ws.modulePrivateWord);
}

static MyError releaseVector(uint32_t vector,
                                      void (*entry)(void),
                                      const CoreWS& ws)
{
    return _swix(OS_Release, _INR(0,2),
                 vector, entry, ws.modulePrivateWord);
}

MyError claimMonitorOutput(CoreWS& ws)
{
    return claimVector(SpriteV, monitor_sprite_vector, ws);
}

MyError releaseMonitorOutput(CoreWS& ws)
{
    return releaseVector(SpriteV, monitor_sprite_vector, ws);
}

int wrch_vector_handler(_kernel_swi_regs* kernelRegs, void* pw)
{
    InterceptorBase::Regs regs(kernelRegs);

    return InterceptWrch::intercept(regs, coreWs(pw)).toCMHG();
}

int colour_vector_handler(_kernel_swi_regs* kernelRegs, void* pw)
{
    InterceptorBase::Regs regs(kernelRegs);

    return InterceptColTrans::intercept(regs, coreWs(pw)).toCMHG();
}

int draw_vector_handler(_kernel_swi_regs* kernelRegs, void* pw)
{
    InterceptorBase::Regs regs(kernelRegs);

    return InterceptDraw::intercept(regs, coreWs(pw)).toCMHG();
}

int byte_vector_handler(_kernel_swi_regs* regs, void* pw)
{
    CoreWS& ws = coreWs(pw);

    if (ws.m_interceptor.hasPassthrough(Passthrough_Byte))
        return VECTOR_PASSON;

    uint32_t reason = regs->r[0] & 0xffu;
    if (reason != 0xDAu && reason != 0xA3u && reason != 0x87u)
        return VECTOR_PASSON;

    if (ws.counting_pass != 0u)
        return VECTOR_CLAIM;

    if (reason == 0x87u) {
        uintptr_t id = (uintptr_t)ws.spriteparams.rawWord(2);
        if (id == 0u)
            return VECTOR_PASSON;

        const Sprite::Header* header = (const Sprite::Header*)id;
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
    AutoPassthrough passthrough(ws.m_interceptor, Passthrough_Byte);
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
    CoreWS& ws = this->ws();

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
    CoreWS& ws = this->ws();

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

void initintercept(CoreWS& ws)
{
    ws.m_interceptor.bind(ws);
    ws.m_interceptor.init();
}

MyError adjustintercept(CoreWS& ws)
{
    ws.m_interceptor.bind(ws);
    return ws.m_interceptor.adjust(nullptr);
}

MyError changeintercept(CoreWS& ws, Intercept wanted)
{
    ws.m_interceptor.bind(ws);
    return ws.m_interceptor.change(nullptr, wanted);
}
