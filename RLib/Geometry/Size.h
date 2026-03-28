#pragma once

#include "RLib/RLib.h"

namespace riscos {
namespace Geometry {

// A Size container, using unsigned values.
struct Size {
    Size() { (void)this; }
    Size(uint32_t width, uint32_t height) : width(width), height(height) { }
    Size(const Size& size) : width(size.width), height(size.height) { }

    uint32_t width, height;
};

} } // namespace riscos::Geometry
