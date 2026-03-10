#ifndef RLIB_FIXEDPOINT_H
#define RLIB_FIXEDPOINT_H

template<uint8_t Shift>
class FixedPointUnit
{
public:
    enum { k_shift = Shift };

    FixedPointUnit() : m_v(0 << k_shift) {}

    // Construct from an integer (exact).
    /*explicit*/ FixedPointUnit(int32_t i) : m_v(i << k_shift) {}

    // Construct from raw underlying fixed-point bits.
    static FixedPointUnit fromRaw(int32_t raw)
    {
        FixedPointUnit r;
        r.m_v = raw;
        return r;
    }

    int32_t raw() const { return m_v; }

    FixedPointUnit operator-() const { return FixedPointUnit::fromRaw(-m_v); }

    FixedPointUnit& operator+=(const FixedPointUnit& o) { m_v += o.m_v; return *this; }
    FixedPointUnit& operator-=(const FixedPointUnit& o) { m_v -= o.m_v; return *this; }

    FixedPointUnit operator+(const FixedPointUnit& o) const { FixedPointUnit r(*this); r += o; return r; }
    FixedPointUnit operator-(const FixedPointUnit& o) const { FixedPointUnit r(*this); r -= o; return r; }

    bool operator==(const FixedPointUnit& o) const { return m_v == o.m_v; }

private:
    int32_t m_v;
};

typedef FixedPointUnit<16> FixedPoint16_16;
typedef FixedPointUnit<24> FixedPoint24_8;

#endif
