#ifndef RLIB_FONT_PAINTTRANSFORM_H
#define RLIB_FONT_PAINTTRANSFORM_H

#include "Offset.h"

#include "RLib/Geometry/LinearTransform.h"

namespace riscos {
namespace Font {

// A font matrix is not quite the same as a Draw::Matrix - the translate
// fields are in OS::Millipoints.
class PaintTransform : public Geometry::LinearTransform {
public:
    typedef Geometry::LinearTransform Base;

    OS::Millipoint e, f;

    PaintTransform() {}

    PaintTransform& operator=(const Base& rhs) {
        a = rhs.a;
        b = rhs.b;
        c = rhs.c;
        d = rhs.d;
        e = OS::Millipoint(0);
        f = OS::Millipoint(0);
        return *this;
    }

    static PaintTransform identity() {
        PaintTransform matrix;
        matrix.a = Base::Unit::fromInt(1);
        matrix.b = Base::Unit::fromInt(0);
        matrix.c = Base::Unit::fromInt(0);
        matrix.d = Base::Unit::fromInt(1);
        matrix.e = OS::Millipoint(0);
        matrix.f = OS::Millipoint(0);
        return matrix;
    }

    bool isIdentity() const {
        return a == Base::Unit::fromInt(1) &&
        b.raw() == 0 &&
        c.raw() == 0 &&
        d == Base::Unit::fromInt(1) &&
        e.raw() == 0 &&
        f.raw() == 0;
    }

    Offset translation() const {
        return Offset(e, f);
    }

    void appendTransform(const Base& transform) {
        Base::operator*=(transform);
    }
};
ASSERT_RISCOS_WORDS(PaintTransform, 6);

} } // namespace riscos::Font

#endif
