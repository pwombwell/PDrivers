#pragma once

#include "RLib/RLib.h"
#include "RLib/Draw.h"

namespace riscos {
namespace Draw {

using riscos::MyError;
using namespace riscos::Draw;

MyError fill(Draw::Path path,
              uint32_t flags,
              const Matrix* matrix,
             Draw::Unit flatness);

MyError stroke(Draw::Path path,
                uint32_t flags,
                const Matrix* matrix,
               Draw::Unit flatness,
               Draw::Unit thickness,
                const Draw::CapJoin* capJoin,
                const Draw::DashPattern* dashPattern);

MyError processPath(Draw::Path path,
                    uint32_t flags,
                    const Matrix* matrix,
                    Draw::Unit flatness,
                    Draw::Unit thickness,
                    const Draw::CapJoin* capJoin,
                    const Draw::DashPattern* dashPattern,
                    Draw::Path buffer);

// Golly, this needs to be improved.
MyError processPathSpecial(Draw::Path path,
                           uint32_t flags,
                           const Matrix* matrix,
                           Draw::Unit flatness,
                           Draw::Unit thickness,
                           const Draw::CapJoin* capJoin,
                           const Draw::DashPattern* dashPattern,
                           uint32_t special,
                           uint32_t& sizeOut);

} } // namespace riscos::Draw
