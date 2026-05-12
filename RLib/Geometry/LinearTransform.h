#ifndef RLIB_GEOMETRY_LINEARTRANSFORM_H
#define RLIB_GEOMETRY_LINEARTRANSFORM_H
#pragma once

#include "RLib/RLib.h"
#include "RLib/Base/Fixed.h"

namespace riscos {
namespace Geometry {

// Four-word 2D linear transform. It transforms vectors/offsets, not points,
// so it deliberately has no translation component.
struct LinearTransform {
    typedef Base::Fixed<16> Unit;

    Unit a, b, c, d;

    LinearTransform& operator*=(const LinearTransform& rhs)
    {
        Unit oldA(a);
        Unit oldB(b);
        Unit oldC(c);
        Unit oldD(d);

        a = Unit::fromRaw((int32_t)(((int64_t)oldA.raw() * rhs.a.raw() +
                                     (int64_t)oldC.raw() * rhs.b.raw()) >> 16));
        b = Unit::fromRaw((int32_t)(((int64_t)oldB.raw() * rhs.a.raw() +
                                     (int64_t)oldD.raw() * rhs.b.raw()) >> 16));
        c = Unit::fromRaw((int32_t)(((int64_t)oldA.raw() * rhs.c.raw() +
                                     (int64_t)oldC.raw() * rhs.d.raw()) >> 16));
        d = Unit::fromRaw((int32_t)(((int64_t)oldB.raw() * rhs.c.raw() +
                                     (int64_t)oldD.raw() * rhs.d.raw()) >> 16));

        return *this;
    }
};
ASSERT_RISCOS_WORDS(LinearTransform, 4);

} } // namespace riscos::Geometry

#endif
