#pragma once

#include "RLib/RLib.h"
#include "RLibX/OS.h" // For OS::Unit - clearly in the wrong directory
#include "Geometry.h"
#include "Base/Fixed.h"

namespace riscos {
namespace Draw {

// A Draw::Unit is a 24:08 fixed point type.
typedef Base::Fixed<8> Unit;
typedef Geometry::Rect<Unit> Rect;
typedef Geometry::Point<Unit> Point;

struct Matrix {
    Base::Fixed<16> a, b, c, d;
    Unit e, f;

    static Matrix identity() {
        Matrix matrix;
        matrix.a = Base::Fixed<16>::fromInt(1);
        matrix.b = Base::Fixed<16>::fromInt(0);
        matrix.c = Base::Fixed<16>::fromInt(0);
        matrix.d = Base::Fixed<16>::fromInt(1);
        matrix.e = Unit::fromInt(0);
        matrix.f = Unit::fromInt(0);
        return matrix;
    }

    static Matrix fromRaw4(const int32_t* raw) {
        Matrix matrix;
        matrix.a = Base::Fixed<16>::fromRaw(raw[0]);
        matrix.b = Base::Fixed<16>::fromRaw(raw[1]);
        matrix.c = Base::Fixed<16>::fromRaw(raw[2]);
        matrix.d = Base::Fixed<16>::fromRaw(raw[3]);
        matrix.e = Unit::fromInt(0);
        matrix.f = Unit::fromInt(0);
        return matrix;
    }

    static Matrix fromRaw6(const int32_t* raw) {
        Matrix matrix;
        matrix.a = Base::Fixed<16>::fromRaw(raw[0]);
        matrix.b = Base::Fixed<16>::fromRaw(raw[1]);
        matrix.c = Base::Fixed<16>::fromRaw(raw[2]);
        matrix.d = Base::Fixed<16>::fromRaw(raw[3]);
        matrix.e = Unit::fromRaw(raw[4]);
        matrix.f = Unit::fromRaw(raw[5]);
        return matrix;
    }

    int32_t* raw() {
        return (int32_t*)(void*)this;
    }

    const int32_t* raw() const {
        return (const int32_t*)(const void*)this;
    }

    bool isIdentity() const {
        return a == Base::Fixed<16>::fromInt(1) &&
               b.raw() == 0 &&
               c.raw() == 0 &&
               d == Base::Fixed<16>::fromInt(1) &&
               e.raw() == 0 &&
               f.raw() == 0;
    }

    void setIdentity() {
        *this = identity();
    }

    void scaleX(const Base::Fixed<16>& s) {
        a *= s;
        c *= s;
        e *= s;
    }

    void scaleY(const Base::Fixed<16>& s) {
        b *= s;
        d *= s;
        f *= s;
    }

    void translate(const Geometry::Offset<Base::Fixed<8> >& s) {
        e += s.dx;
        f += s.dy;
    }

    Point transformPoint(const Point& p) const {
        int64_t x = ((int64_t)a.raw() * p.x.raw()) + ((int64_t)c.raw() * p.y.raw());
        int64_t y = ((int64_t)b.raw() * p.x.raw()) + ((int64_t)d.raw() * p.y.raw());
        return Point(Unit::fromRaw(x >> 16) + e, Unit::fromRaw(y >> 16) + f);
    }
};

} // namespace Draw

// Some conversions. Best placed outside the Draw namespace so they're more
// easily found by the compiler.
inline Draw::Unit& operator+=(Draw::Unit& lhs, const OS::Unit& rhs) {
    lhs += Draw::Unit::fromInt(rhs.raw());
    return lhs;
}

inline Draw::Unit& operator-=(Draw::Unit& lhs, const OS::Unit& rhs) {
    lhs -= Draw::Unit::fromInt(rhs.raw());
    return lhs;
}

} // namespace riscos
