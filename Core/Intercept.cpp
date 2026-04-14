#include "cmhg.h"

#include "PDriver.h"
#include "Intercept.h"

#include "ColTrans.h"
#include "Colour.h"
#include "Device.h"
#include "Draw.h"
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
    if (ws.currentJob() == nullptr)
        return false;

    if (ws.spriteparams.rawWord(2) == 0u)
        return true;

    return ws.spriteparams.rawWord(0) == ws.currentJob()->jobspriteparams.rawWord(0) &&
           ws.spriteparams.rawWord(1) == ws.currentJob()->jobspriteparams.rawWord(1) &&
           ws.spriteparams.rawWord(2) == ws.currentJob()->jobspriteparams.rawWord(2);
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

// cmhg entry point.
int wrch_vector_handler(_kernel_swi_regs* kernelRegs, void* pw)
{
    OS::Regs regs(kernelRegs);

    return InterceptWrch::handler(regs, CoreWS::instance()).toCMHG();
}

// cmhg entry point.
int colour_vector_handler(_kernel_swi_regs* kernelRegs, void* pw)
{
    OS::Regs regs(kernelRegs);

    return InterceptColTrans::intercept(regs, CoreWS::instance()).toCMHG();
}

// cmhg entry point.
int draw_vector_handler(_kernel_swi_regs* kernelRegs, void* pw)
{
    OS::Regs regs(kernelRegs);

    return InterceptDraw::intercept(regs, CoreWS::instance()).toCMHG();
}

// cmhg entry point.
int byte_vector_handler(_kernel_swi_regs* regs, void* pw)
{
    CoreWS& ws(CoreWS::instance());

    if (ws.m_interceptMgr.hasPassthrough(Passthrough_Byte))
        return VECTOR_PASSON;

    uint32_t reason = regs->r[0] & 0xffu;
    if (reason != 0xDAu && reason != 0xA3u && reason != 0x87u)
        return VECTOR_PASSON;

    if (ws.m_countingPass)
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

    if (ws.currentJob() == nullptr)
        return VECTOR_PASSON;

    if (reason == 0xA3u) {
        uint32_t length = regs->r[2] & 0xffu;
        if ((regs->r[1] & 0xffu) != 0xF2u || length > 64u)
            return VECTOR_PASSON;

        ws.currentJob()->dottedlength = (uint8_t)length;
        if (length == 0u)
            setDefaultDotPattern(*ws.currentJob());
        return VECTOR_CLAIM;
    }

    uint32_t r0 = 0xDAu;
    uint32_t r1 = 0u;
    uint32_t r2 = 255u;
    AutoPassthrough passthrough(ws.m_interceptMgr, Passthrough_Byte);
    (void)passthrough;
    MyError err =
        XOS_CallAVector(ByteV, &r0, &r1, &r2, nullptr, nullptr, nullptr, nullptr, nullptr);
    if (err != nullptr)
        return VECTOR_ERROR(err);

    uint32_t oldQueuePos = ws.currentJob()->wrch().queuePos();
    uint32_t negativeQueuePos = 0u - oldQueuePos;
    uint32_t newQueuePos = ((regs->r[2] & negativeQueuePos) ^ regs->r[1]);
    newQueuePos = 0u - newQueuePos;
    ws.currentJob()->wrch().setQueuePos((uint8_t)newQueuePos);
    regs->r[1] = negativeQueuePos & 0xffu;
    regs->r[2] = r2;
    return VECTOR_CLAIM;
}

void broadcast_vdu5_changed(CoreWS& ws, uint32_t code)
{
    JobManager& jobMgr(ws.jobMgr());

    CoreJobWS* initialJob = jobMgr.current();
    CoreJobWS* job = jobMgr.list();

    while (job) {
        jobMgr.temporarilySetJob(job);

        vdu5_changed(ws, code);

        job = job->joblink;
    }

    jobMgr.temporarilySetJob(initialJob); // reset to initial.
}

// Interceptor ----------------------------------------------------------------
// `initintercept`
void InterceptManager::init()
{
    m_intercepting = Intercept_None;
    m_shouldIntercept = Intercept_All;
    m_passthrough = Passthrough_None;
    m_wimpReportFlag = false;

    m_ws.spriteparams.setToScreen();
}

MyError InterceptManager::adjust(MyError errIn)
{
    return change(errIn, m_shouldIntercept, false);
}

MyError InterceptManager::change(MyError errIn, Intercept wanted)
{
    m_shouldIntercept = wanted;

    return change(errIn, wanted, false);
}

MyError InterceptManager::change(MyError errIn, Intercept wanted, bool recursed)
{
    MyError err;
    Intercept active = m_intercepting;

    if (wanted != Intercept_None) {
        if (m_wimpReportFlag || !outputToCurrentJob(m_ws)) {
            wanted = Intercept_None;
        }
    }

    Intercept changed = wanted ^ active;
    if (changed == Intercept_None)
        return nullptr;

    if (!!(changed & Intercept_Wrch)) {
        if (!!(wanted & Intercept_Wrch)) {
            err = claimVector(WrchV, wrch_vector, m_ws);
            if (err == nullptr)
                broadcast_vdu5_changed(m_ws, 0);
        } else {
            err = releaseVector(WrchV, wrch_vector, m_ws);
        }
        if (err != nullptr)
            goto fail;
        active ^= Intercept_Wrch;
    }

    if (!!(changed & Intercept_ColTrans)) {
        if (!!(wanted & Intercept_ColTrans)) {
            err = claimVector(ColourV, colour_vector, m_ws);
        } else {
            err = releaseVector(ColourV, colour_vector, m_ws);
        }
        if (err != nullptr)
            goto fail;
        active ^= Intercept_ColTrans;
    }

    if (!!(changed & Intercept_Draw)) {
        if (!!(wanted & Intercept_Draw)) {
            err = claimVector(DrawV, draw_vector, m_ws);
        } else {
            err = releaseVector(DrawV, draw_vector, m_ws);
        }
        if (err != nullptr)
            goto fail;
        active ^= Intercept_Draw;
    }

    if (!!(changed & Intercept_Sprite)) {
        if (!!(wanted & Intercept_Sprite)) {
            err = claimVector(SpriteV, sprite_vector, m_ws);
        } else {
            err = releaseVector(SpriteV, sprite_vector, m_ws);
        }
        if (err != nullptr)
            goto fail;
        active ^= Intercept_Sprite;
    }

    if (!!(changed & Intercept_Byte)) {
        if (!!(wanted & Intercept_Byte)) {
            err = claimVector(ByteV, byte_vector, m_ws);
        } else {
            err = releaseVector(ByteV, byte_vector, m_ws);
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

MyError adjustintercept(CoreWS& ws)
{
    return ws.m_interceptMgr.adjust(nullptr);
}

MyError changeintercept(CoreWS& ws, Intercept wanted)
{
    return ws.m_interceptMgr.change(nullptr, wanted);
}
