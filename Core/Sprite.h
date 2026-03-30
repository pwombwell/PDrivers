#ifndef CORE_SPRITE_H
#define CORE_SPRITE_H

#include <stdint.h>

#include "kernel.h"

#include "Intercept.h"

class CoreWS;
class CoreJobWS;

class InterceptSprite : public InterceptorBase
{
public:
    static int intercept(_kernel_swi_regs* regs, CoreWS& ws);
    static int monitor(_kernel_swi_regs* regs, CoreWS& ws);

private:
    InterceptSprite(CoreWS& ws, CoreJobWS& job)
        : m_ws(ws), m_job(job)
    { }

    int badOperation();
    int begin();
    int finish(MyError err);

    int handleSelect(_kernel_swi_regs* regs);
    int handlePut(_kernel_swi_regs* regs,
                  int32_t x,
                  int32_t y,
                  const int32_t* scale);
    int handleMask(_kernel_swi_regs* regs,
                   int32_t x,
                   int32_t y,
                   const int32_t* scale);
    int handleTransformed(_kernel_swi_regs* regs);

    static bool supportedReason(uint32_t reason);
    static bool badReason(uint32_t reason);
    static const int32_t* matrixOrIdentity(uint32_t flags,
                                           const int32_t* matrixOrCoords);

private:
    CoreWS& m_ws;
    CoreJobWS& m_job;
};

#endif
