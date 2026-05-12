#ifndef RLIB_FONT_OFFSET_H
#define RLIB_FONT_OFFSET_H

#include "RLib/Geometry/LinearTransform.h"
#include "RLib/Geometry/Offset.h"
#include "RLibX/OS.h"

namespace riscos {
namespace Font {

struct Offset : public Geometry::Offset<OS::Millipoint> {
    typedef Geometry::Offset<OS::Millipoint> Base;

    Offset() : Base() {}
    Offset(OS::Millipoint dx, OS::Millipoint dy) : Base(dx, dy) {}
    /*explicit*/ Offset(const Base& rhs) : Base(rhs) {}

    Offset transformBy(const Geometry::LinearTransform& transform) const {
        int32_t x = dx.raw();
        int32_t y = dy.raw();

        return Offset(OS::Millipoint((int32_t)(((int64_t)transform.a.raw() * x +
                                                (int64_t)transform.c.raw() * y) >> 16)),
                      OS::Millipoint((int32_t)(((int64_t)transform.b.raw() * x +
                                                (int64_t)transform.d.raw() * y) >> 16)));
    }
};

} } // namespace riscos::Font

#endif
