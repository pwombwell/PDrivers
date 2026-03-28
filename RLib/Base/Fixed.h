#pragma once
#ifndef RLIB_UTILS_FIXED_H
#define RLIB_UTILS_FIXED_H

#include "NumericLimits.h"

#include <stdint.h>

namespace riscos {
namespace Base {

template<uint8_t FractionBits>
class Fixed
{
public:
    enum { k_fractionBits = FractionBits };

    Fixed() : m_v(0) {}
    Fixed(const Fixed& rhs) : m_v(rhs.m_v) {}
//    explicit Fixed(int32_t i) : m_v(i << k_fractionBits) {}

    Fixed& operator=(const Fixed& rhs) {
        m_v = rhs.m_v;
        return *this;
    }

    // Construct from an integer.
    static Fixed fromInt(int32_t i) {
        Fixed r;
        r.m_v = i << k_fractionBits;
        return r;
    }

    // Construct from raw underlying fixed-point bits.
    static Fixed fromRaw(int32_t raw) {
        Fixed r;
        r.m_v = raw;
        return r;
    }

    int32_t raw() const { return m_v; }

    int32_t toIntTruncated() const { return m_v >> k_fractionBits; }

    Fixed operator-() const { return Fixed::fromRaw(-m_v); }

    Fixed& operator+=(const Fixed& o) { m_v += o.m_v; return *this; }
    Fixed& operator-=(const Fixed& o) { m_v -= o.m_v; return *this; }
    Fixed& operator*=(int32_t i) { m_v *= i; return *this; }
    Fixed& operator/=(int32_t i) { m_v /= i; return *this; }

    Fixed operator+(const Fixed& o) const { Fixed r(*this); r += o; return r; }
    Fixed operator-(const Fixed& o) const { Fixed r(*this); r -= o; return r; }
    Fixed operator*(int32_t i) const { Fixed r(*this); r *= i; return r; }
    Fixed operator/(int32_t i) const { Fixed r(*this); r /= i; return r; }

    bool operator==(const Fixed& o) const { return m_v == o.m_v; }
    bool operator!=(const Fixed& o) const { return m_v != o.m_v; }
    bool operator< (const Fixed& o) const { return m_v < o.m_v; }
    bool operator<=(const Fixed& o) const { return m_v <= o.m_v; }
    bool operator> (const Fixed& o) const { return m_v > o.m_v; }
    bool operator>=(const Fixed& o) const { return m_v >= o.m_v; }

private:
    int32_t m_v;
};

// Fails on Norcroft C++.
// template<uint8_t FractionBits>
// struct NumericLimits< Fixed<FractionBits> >
// {
//     static Fixed<FractionBits> min() {
//         return Fixed<FractionBits>::fromRaw(1);
//     }
// 
//     static Fixed<FractionBits> max() {
//         return Fixed<FractionBits>::fromRaw(0x7fffffff);
//     }
// 
//     static Fixed<FractionBits> lowest() {
//         return Fixed<FractionBits>::fromRaw((int32_t)0x80000000u);
//     }
// };
template<uint8_t FractionBits>
inline Fixed<FractionBits> numericMax(Fixed<FractionBits>*) {
    return Fixed<FractionBits>::fromRaw(0x7fffffff);
}
template<uint8_t FractionBits>
inline Fixed<FractionBits> numericLowest(Fixed<FractionBits>*) {
    return Fixed<FractionBits>::fromRaw((int32_t)0x80000000u);
}

typedef Fixed<8> _DrawUnit;

} } // namespace riscos::Base

#endif
