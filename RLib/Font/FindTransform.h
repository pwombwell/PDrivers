#ifndef RLIB_FONT_FINDTRANSFORM_H
#define RLIB_FONT_FINDTRANSFORM_H

namespace riscos {
namespace Font {

// RISC OS Font_FindFont \M transform. The linear part is 16.16 fixed point;
// translation is in 1/1000 em, not Draw units or millipoints.
class FindTransform
{
public:
    FindTransform()
        : m_a(Draw::TransformUnit::fromInt(1))
        , m_b(Draw::TransformUnit::fromInt(0))
        , m_c(Draw::TransformUnit::fromInt(0))
        , m_d(Draw::TransformUnit::fromInt(1))
        , m_e(0)
        , m_f(0)
    {
    }

    static FindTransform identity() { return FindTransform(); }

    void setRaw(const int32_t raw[6])
    {
        m_a = Draw::TransformUnit::fromRaw(raw[0]);
        m_b = Draw::TransformUnit::fromRaw(raw[1]);
        m_c = Draw::TransformUnit::fromRaw(raw[2]);
        m_d = Draw::TransformUnit::fromRaw(raw[3]);
        m_e = raw[4];
        m_f = raw[5];
    }

    void append(const FindTransform& rhs)
    {
        Draw::TransformUnit a(m_a);
        Draw::TransformUnit b(m_b);
        Draw::TransformUnit c(m_c);
        Draw::TransformUnit d(m_d);
        int32_t e = m_e;
        int32_t f = m_f;

        m_a = Draw::TransformUnit::fromRaw((int32_t)(((int64_t)a.raw() * rhs.m_a.raw() +
                                                      (int64_t)c.raw() * rhs.m_b.raw()) >> 16));
        m_b = Draw::TransformUnit::fromRaw((int32_t)(((int64_t)b.raw() * rhs.m_a.raw() +
                                                      (int64_t)d.raw() * rhs.m_b.raw()) >> 16));
        m_c = Draw::TransformUnit::fromRaw((int32_t)(((int64_t)a.raw() * rhs.m_c.raw() +
                                                      (int64_t)c.raw() * rhs.m_d.raw()) >> 16));
        m_d = Draw::TransformUnit::fromRaw((int32_t)(((int64_t)b.raw() * rhs.m_c.raw() +
                                                      (int64_t)d.raw() * rhs.m_d.raw()) >> 16));
        m_e = e + (int32_t)(((int64_t)a.raw() * rhs.m_e +
                             (int64_t)c.raw() * rhs.m_f) >> 16);
        m_f = f + (int32_t)(((int64_t)b.raw() * rhs.m_e +
                             (int64_t)d.raw() * rhs.m_f) >> 16);
    }

    bool isIdentity() const
    {
        return m_a == Draw::TransformUnit::fromInt(1) &&
        m_b.raw() == 0 &&
        m_c.raw() == 0 &&
        m_d == Draw::TransformUnit::fromInt(1) &&
        m_e == 0 &&
        m_f == 0;
    }

    Draw::TransformUnit a() const { return m_a; }
    Draw::TransformUnit b() const { return m_b; }
    Draw::TransformUnit c() const { return m_c; }
    Draw::TransformUnit d() const { return m_d; }
    int32_t e() const { return m_e; }
    int32_t f() const { return m_f; }

private:
    Draw::TransformUnit m_a;
    Draw::TransformUnit m_b;
    Draw::TransformUnit m_c;
    Draw::TransformUnit m_d;
    int32_t             m_e;
    int32_t             m_f;
};

} } // namespace riscos::Font

#endif
