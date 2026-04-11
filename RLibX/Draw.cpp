#include "kernel.h"

#include "Draw.h"

#include "swis.h"

namespace riscos {
namespace Draw {

MyError xfill(const void* path,
                   uint32_t flags,
                   const Matrix* matrix,
                   int32_t flatness)
{
    return _swix(Draw_Fill, _INR(0,3),
                 path, flags, matrix, flatness);
}

MyError xstroke(const void* path,
                     uint32_t flags,
                     const Matrix* matrix,
                     int32_t flatness,
                     int32_t thickness,
                     const uint32_t* capJoin,
                     const uint32_t* dash)
{
    return _swix(Draw_Stroke, _INR(0,6),
                 path, flags, matrix, flatness, thickness, capJoin, dash);
}

MyError xprocessPath(const void* path,
                          uint32_t flags,
                          const Matrix* matrix,
                          uint32_t flatness,
                          uint32_t reasonOrBuffer,
                          uint32_t& sizeOut)
{
    return _swix(Draw_ProcessPath, _INR(0,5) | _OUT(5),
                 path, flags, matrix, flatness, reasonOrBuffer, sizeOut,
                 &sizeOut);
}

} } // namespace riscos::Draw
