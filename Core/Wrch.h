#ifndef CORE_WRCH_H
#define CORE_WRCH_H

#include <stdint.h>

#include "Intercept.h"

class CoreJobWS;
class CoreWS;

class InterceptWrch : public InterceptorBase {
public:
    static VectorReturn intercept(Regs& regs, CoreWS& ws);

    MyError passControlSeq(uint8_t initial);

private:
    InterceptWrch(CoreWS& ws, CoreJobWS& job, FileHandle handle, Regs& regs)
        : m_ws(ws), m_job(job), m_handle(handle), m_regs(regs)
    { }

    // Continuation of `interceptwrch`, but as a class member.
    VectorReturn intercept();

    VectorReturn finish(VectorReturn ret);
    VectorReturn passDownChar(uint8_t ch);
    VectorReturn passDownString(const uint8_t* str, uint32_t length);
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
    MyError vdu23_17();
    MyError vdu23();
    MyError setClipBox();
    MyError plot();

private:
    CoreWS&     m_ws;
    CoreJobWS&  m_job;
    FileHandle  m_handle;

    Regs&       m_regs;
};

/* The WrchV interception routine. */
MyError interceptwrch(CoreWS& ws, uint8_t ch);

/* Deal with a VDU 26 sequence (set default box and cursors). */
MyError wrch_defaultbox(CoreWS& ws);

/* Deal with OS_SpriteOp reason code &18 (select sprite for VDU code). */
MyError wrch_selectsprite(CoreWS& ws,
                                  const void *sprite_area,
                                  const void *sprite_name);

#endif
