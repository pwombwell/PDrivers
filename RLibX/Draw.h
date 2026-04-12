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

static MyError processPath(const Draw::PathComponent* path,
                           uint32_t flags,
                           const Matrix* matrix,
                           uint32_t flatness,
                           uint32_t thickness,
                           const uint32_t* cap_join,
                           const uint32_t* dash,
                           Draw::PathComponent* buffer);

// Golly, this needs to be improved.
static MyError processPathSpecial(const Draw::PathComponent* path,
                                  uint32_t flags,
                                  const Matrix* matrix,
                                  uint32_t flatness,
                                  uint32_t thickness,
                                  const uint32_t* cap_join,
                                  const uint32_t* dash,
                                  uint32_t special,
                                  uint32_t& sizeOut);

} } // namespace riscos::Draw
