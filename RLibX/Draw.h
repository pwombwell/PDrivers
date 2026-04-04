#pragma once

#include "RLib/RLib.h"
#include "RLib/Draw.h"

namespace riscos {
namespace Draw {

using riscos::MyError;
using namespace riscos::Draw;

static MyError xfill(const void* path,
                    uint32_t flags,
                    const Matrix* matrix,
                    int32_t flatness);
static MyError xstroke(const void* path,
                      uint32_t flags,
                      const Matrix* matrix,
                      int32_t flatness,
                      int32_t thickness,
                      const uint32_t* capJoin,
                      const uint32_t* dash);
static MyError xprocessPath(const void* path,
                           uint32_t flags,
                           const Matrix* matrix,
                           uint32_t flatness,
                           uint32_t reasonOrBuffer,
                           uint32_t& sizeOut);

} } // namespace riscos::Draw
