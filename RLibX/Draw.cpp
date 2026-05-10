#include "kernel.h"

#include "Draw.h"

#include "swis.h"

namespace riscos {
namespace Draw {

MyError fill(Draw::Path path,
             uint32_t flags,
             const Matrix* matrix,
             Draw::Unit flatness)
{
    return _swix(Draw_Fill, _INR(0,3),
                 path.components(), flags, matrix, flatness.raw());
}

MyError stroke(Draw::Path path,
               uint32_t flags,
               const Matrix* matrix,
               Draw::Unit flatness,
               Draw::Unit thickness,
               const Draw::CapJoin* capJoin,
               const Draw::DashPattern* dashPattern)
{
    return _swix(Draw_Stroke, _INR(0,6),
                 path.components(), flags, matrix,
                 flatness.raw(), thickness.raw(), capJoin, dashPattern);
}

MyError processPath(Draw::Path path,
                     uint32_t flags,
                     const Matrix* matrix,
                    Draw::Unit flatness,
                     uint32_t reasonOrBuffer,
                     uint32_t& sizeOut)
{
    return _swix(Draw_ProcessPath, _INR(0,5) | _OUT(5),
                 path.components(), flags, matrix, flatness.raw(), reasonOrBuffer, sizeOut,
                 &sizeOut);
}

MyError processPath(Draw::Path path,
                    uint32_t flags,
                    const Matrix* matrix,
                    Draw::Unit flatness,
                    Draw::Unit thickness,
                    const Draw::CapJoin* capJoin,
                    const Draw::DashPattern* dashPattern,
                    Draw::Path buffer)
{
    return _swix(Draw_ProcessPath, _INR(0,7),
                 path.components(), flags, matrix, flatness.raw(), thickness.raw(),
                 capJoin, dashPattern, buffer.components());
}

MyError processPathSpecial(Draw::Path path,
                           uint32_t flags,
                           const Matrix* matrix,
                           Draw::Unit flatness,
                           Draw::Unit thickness,
                           const Draw::CapJoin* capJoin,
                           const Draw::DashPattern* dashPattern,
                           uint32_t special,
                           uint32_t& sizeOut)
{
    return _swix(Draw_ProcessPath, _INR(0,7) | _OUT(5),
                 path.components(), flags, matrix, flatness.raw(), thickness.raw(),
                 capJoin, dashPattern, special,
                 &sizeOut);
}

} } // namespace riscos::Draw
