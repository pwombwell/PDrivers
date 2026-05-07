#ifndef CORE_WRCH_H
#define CORE_WRCH_H

#include "InterceptManager.h"

#include "RLib/OS/Vector.h"

#include <stdint.h>

class CoreJobWS;
class CoreWS;

class InterceptWrch : public InterceptorBase {
public:
    static VectorReturn intercept(uint32_t c, vectortrap_f trap, void* trappw);

private:
    InterceptWrch(CoreJobWS& job, vectortrap_f trap, void* trappw)
        : m_job(job), m_trap(trap), m_trappw(trappw)
    { }

    // Continuation of `interceptwrch`, but as a class member.
    VectorReturn intercept(uint32_t c);

    // `interceptwrch_notqueueing`
    VectorReturn notQueueing(uint32_t c);

    VectorReturn finish(VectorReturn ret);
    VectorReturn passDownChar(uint32_t c);
    VectorReturn passDownString(const uint8_t* str, uint32_t length);
    VectorReturn passControlSeq(uint8_t initial);
    VectorReturn controlSequence(uint8_t initial);
    MyError noPrinterControl();
    MyError noVDU4Chars();
    MyError clearBox();
    MyError noModeChanges();
    MyError cannotHandleVDU23();
    MyError deleteChar();
    MyError setDotPattern();
    MyError setCursorControl();
    MyError setFGTint();
    MyError setBGTint();
    MyError changeCharSize();
    VectorReturn vdu23_17();
    VectorReturn vdu23();
    MyError setClipBox();
    MyError plot();

private:
    CoreJobWS&      m_job;

    vectortrap_f    m_trap;
    void*           m_trappw;
};


/* Deal with a VDU 26 sequence (set default box and cursors). */
MyError wrch_defaultbox(CoreJobWS& job);

namespace riscos { namespace Sprite { class Selector; } }

// Deal with OS_SpriteOp reason code &18 (24) (select sprite for VDU code).
// https://www.riscosopen.org/wiki/documentation/show/OS_SpriteOp%2024
//
// Sprite Area is always System Sprite area.
MyError wrch_selectsprite(const Sprite::Selector& sprite, CoreJobWS& job);

#endif
