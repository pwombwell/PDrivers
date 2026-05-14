#ifndef RLIB_FONT_FINDTRANSFORM_H
#define RLIB_FONT_FINDTRANSFORM_H

#include "RLib/Geometry/LinearTransform.h"

namespace riscos {
namespace Font {

// RISC OS Font_FindFont \M transform. The linear part is 16.16 fixed point.
// Translation is in 1/1000 em (of that font), not Draw units or millipoints.
class FindTransform : public Geometry::LinearTransform
{
public:
    typedef Geometry::LinearTransform Base;

    FindTransform()
        : m_e(0)
        , m_f(0)
    {
        a = Base::Unit::fromInt(1);
        b = Base::Unit::fromInt(0);
        c = Base::Unit::fromInt(0);
        d = Base::Unit::fromInt(1);
    }

    static FindTransform identity() { return FindTransform(); }

    // For casting to/from int32_t[6]. Requires asserts below.
    int32_t* rawWords() { return reinterpret_cast<int32_t*>(this); }
    const int32_t* rawWords() const { return reinterpret_cast<const int32_t*>(this); }

    void append(const FindTransform& rhs) {
        Base::Unit oldA(a);
        Base::Unit oldB(b);
        Base::Unit oldC(c);
        Base::Unit oldD(d);
        int32_t e = m_e;
        int32_t f = m_f;

        a = Base::Unit::fromRaw((int32_t)(((int64_t)oldA.raw() * rhs.a.raw() +
                                           (int64_t)oldC.raw() * rhs.b.raw()) >> 16));
        b = Base::Unit::fromRaw((int32_t)(((int64_t)oldB.raw() * rhs.a.raw() +
                                           (int64_t)oldD.raw() * rhs.b.raw()) >> 16));
        c = Base::Unit::fromRaw((int32_t)(((int64_t)oldA.raw() * rhs.c.raw() +
                                           (int64_t)oldC.raw() * rhs.d.raw()) >> 16));
        d = Base::Unit::fromRaw((int32_t)(((int64_t)oldB.raw() * rhs.c.raw() +
                                           (int64_t)oldD.raw() * rhs.d.raw()) >> 16));
        m_e = e + (int32_t)(((int64_t)oldA.raw() * rhs.m_e +
                             (int64_t)oldC.raw() * rhs.m_f) >> 16);
        m_f = f + (int32_t)(((int64_t)oldB.raw() * rhs.m_e +
                             (int64_t)oldD.raw() * rhs.m_f) >> 16);
    }

    bool isIdentity() const {
        return a == Base::Unit::fromInt(1) &&
        b.raw() == 0 &&
        c.raw() == 0 &&
        d == Base::Unit::fromInt(1) &&
        m_e == 0 &&
        m_f == 0;
    }

    // Translation, in 1/1000ths em, of the current font.
    // FIXME: I've not created a type for these yet.
    int32_t e() const { return m_e; }
    int32_t f() const { return m_f; }

private:
    int32_t             m_e;
    int32_t             m_f;
};
ASSERT_RISCOS_WORDS(FindTransform, 6);
ASSERT_HOST_BYTES(FindTransform, sizeof(int32_t[6]));

} } // namespace riscos::Font

#endif
