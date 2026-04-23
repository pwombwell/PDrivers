#ifndef CORE_SPRITE_H
#define CORE_SPRITE_H

#include "Intercept.h"

#include "RLib/OS.h"
#include "RLib/Geometry.h"
#include "RLib/OS/Vector.h"
#include "RLibX/Sprite.h"

#include <stdint.h>

class CoreWS;
class CoreJobWS;

using namespace riscos::Geometry;

class InterceptSprite : public InterceptorBase
{
public:
    static VectorReturn intercept(OS::Regs& regs, CoreWS& ws);
    static VectorReturn monitor(OS::Regs regs, CoreWS& ws,
                                vectortrap_f trap, void *trappw);

private:
    InterceptSprite(CoreWS& ws, CoreJobWS& job)
        : m_ws(ws), m_job(job)
    { }

    MyError badOperation();
    VectorReturn begin();
    VectorReturn finish(MyError err);

    VectorReturn handleSelect(OS::Regs& regs);
    VectorReturn handlePut(uint32_t reason,
                           const Sprite::Selector& sprite,
                           Point<OS::Unit> point,
                           OS::GCOLAction gcolAction,
                           const Sprite::ScaleFactor* scale,
                           const ColourTrans::Block* colTrans);

    VectorReturn handleMask(uint32_t reason,
                            const Sprite::Selector& sprite,
                            Point<OS::Unit> point,
                            const Sprite::ScaleFactor* scale);

    VectorReturn handleSpriteTransformed(uint32_t reason,
                                         const Sprite::Selector& sprite,
                                         uint32_t flags,
                                         const Rect<OS::Unit>* sourceRect,
                                         OS::GCOLAction gcolAction,
                                         const uint32_t* matrixOrCoords,
                                         const ColourTrans::Block* colTrans);

    VectorReturn handleMaskTransformed(uint32_t reason,
                                       const Sprite::Selector& sprite,
                                       uint32_t flags,
                                       const Rect<OS::Unit>* sourceRect,
                                       OS::GCOLAction gcolAction,
                                       const uint32_t* matrixOrCoords);

    static bool supportedReason(uint32_t reason);
    static bool badReason(uint32_t reason);

private:
    CoreWS& m_ws;
    CoreJobWS& m_job;
};

#endif
