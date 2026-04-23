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

#include "RLib/OS/Vector.h"

#include <string.h>

void broadcast_vdu5_changed(CoreWS& ws, uint32_t code);

extern VectorReturn interceptcolour(CoreWS* ws, int* r);

static bool outputToCurrentJob(const CoreWS& ws)
{
    CoreJobWS* job = ws.currentJob();
    if (!job)
        return false;

    return ws.spriteMonitor().isRedirectionToJob(*job);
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

    if (reason == 0x87) {
        // Return screen mode (ModeSpecifier)
        // https://www.riscosopen.org/wiki/documentation/show/OS_Byte%20135

        // If output is going to the sprite buffer, look up its mode directly.
        // This is to avoid address exceptions if the sprite is small.
        SpriteMonitor& spriteMonitor(ws.spriteMonitor());

        if (spriteMonitor.isRedirectionToScreen())
            return VECTOR_PASSON;

        // Selector id is always be stored in absolute form.
        Sprite::Id& id = spriteMonitor.currentSpriteId();

        regs->r[1] = 0; // character not recognised
        regs->r[2] = (uint32_t)id.header();
        return VECTOR_CLAIM;
    }

    if (ws.currentJob() == nullptr)
        return VECTOR_PASSON;

    CoreJobWS& job(*ws.currentJob());

    if (reason == 0xA3u) {
        uint32_t length = regs->r[2] & 0xffu;
        if ((regs->r[1] & 0xffu) != 0xF2u || length > 64u)
            return VECTOR_PASSON;

        job.dottedlength = (uint8_t)length;
        if (length == 0)
            job.setDefaultDotPattern();

        return VECTOR_CLAIM;
    }

    uint32_t r0 = 0xDAu;
    uint32_t r1 = 0u;
    uint32_t r2 = 255u;
    AutoPassthrough passthrough(ws.m_interceptMgr, Passthrough_Byte);
    (void)passthrough;
    MyError err =
        XOS_CallAVector(OS::Vector_ByteV, &r0, &r1, &r2, nullptr, nullptr, nullptr, nullptr, nullptr);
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

    CoreJobWS* job = jobMgr.list();

    while (job) {
        vdu5_changed(*job, code);

        job = job->joblink;
    }
}

// Interceptor ----------------------------------------------------------------
// `initintercept`
void InterceptManager::init()
{
    m_intercepting = Intercept_None;
    m_shouldIntercept = Intercept_All;
    m_passthrough = Passthrough_None;
    m_wimpReportFlag = false;

    m_ws.spriteMonitor().setToScreen();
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

// FIXME: No interception!
return nullptr;

    CoreWS& ws(CoreWS::instance());

    if (!!(changed & Intercept_Wrch)) {
        if (!!(wanted & Intercept_Wrch)) {
            err = ws.claimVector(OS::Vector_WrchV, wrch_vector);
            if (err == nullptr)
                broadcast_vdu5_changed(m_ws, 0);
        } else {
            err = ws.releaseVector(OS::Vector_WrchV, wrch_vector);
        }
        if (err != nullptr)
            goto fail;
        active ^= Intercept_Wrch;
    }

    if (!!(changed & Intercept_ColTrans)) {
        if (!!(wanted & Intercept_ColTrans)) {
            err = ws.claimVector(OS::Vector_ColourV, colour_vector);
        } else {
            err = ws.releaseVector(OS::Vector_ColourV, colour_vector);
        }
        if (err != nullptr)
            goto fail;
        active ^= Intercept_ColTrans;
    }

    if (!!(changed & Intercept_Draw)) {
        if (!!(wanted & Intercept_Draw)) {
            err = ws.claimVector(OS::Vector_DrawV, draw_vector);
        } else {
            err = ws.releaseVector(OS::Vector_DrawV, draw_vector);
        }
        if (err != nullptr)
            goto fail;
        active ^= Intercept_Draw;
    }

    if (!!(changed & Intercept_Sprite)) {
        if (!!(wanted & Intercept_Sprite)) {
            err = ws.claimVector(OS::Vector_SpriteV, sprite_vector);
        } else {
            err = ws.releaseVector(OS::Vector_SpriteV, sprite_vector);
        }
        if (err != nullptr)
            goto fail;
        active ^= Intercept_Sprite;
    }

    if (!!(changed & Intercept_Byte)) {
        if (!!(wanted & Intercept_Byte)) {
            err = ws.claimVector(OS::Vector_ByteV, byte_vector);
        } else {
            err = ws.releaseVector(OS::Vector_ByteV, byte_vector);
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
