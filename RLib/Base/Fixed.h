#pragma once
#ifndef RLIB_UTILS_FIXED_H
#define RLIB_UTILS_FIXED_H

#include "NumericLimits.h"

#include <stdint.h>

namespace riscos {
namespace Base {

template<uint8_t Shift>
class Fixed
{
public:
    enum { kShift = Shift };

    Fixed() : m_v(0) {}
    Fixed(const Fixed& rhs) : m_v(rhs.m_v) {}
//    explicit Fixed(int32_t i) : m_v(i << Shift) {}

    Fixed& operator=(const Fixed& rhs) {
        m_v = rhs.m_v;
        return *this;
    }

    // Construct from an integer.
    static Fixed fromInt(int32_t i) {
        Fixed r;
        r.m_v = i << Shift;
        return r;
    }

    // Construct from raw underlying fixed-point bits.
    static Fixed fromRaw(int32_t raw) {
        Fixed r;
        r.m_v = raw;
        return r;
    }

    int32_t raw() const { return m_v; }

    int32_t toIntTruncated() const { return m_v >> Shift; }

    Fixed operator-() const { return Fixed::fromRaw(-m_v); }

    Fixed& operator+=(const Fixed& o) { m_v += o.m_v; return *this; }
    Fixed& operator-=(const Fixed& o) { m_v -= o.m_v; return *this; }

    template<uint8_t S> Fixed& operator*=(const Fixed<S>& v) {
        m_v = (int32_t)(((int64_t)m_v * v.raw()) >> S); return *this;
    }
    Fixed& operator*=(int32_t i) { m_v *= i; return *this; }
    Fixed& operator/=(int32_t i); // wrong rounding: { m_v /= i; return *this; }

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

template<uint8_t Shift>
Fixed<Shift>& Fixed<Shift>::operator/=(int32_t i)
{
    m_v = (m_v >= 0) ? ((m_v + i / 2) / i)
                     : -(((-m_v) + i / 2) / i);
    return *this;
}

// Fails on Norcroft C++.
// template<uint8_t Shift>
// struct NumericLimits< Fixed<Shift> >
// {
//     static Fixed<Shift> min() {
//         return Fixed<Shift>::fromRaw(1);
//     }
// 
//     static Fixed<Shift> max() {
//         return Fixed<Shift>::fromRaw(0x7fffffff);
//     }
// 
//     static Fixed<Shift> lowest() {
//         return Fixed<Shift>::fromRaw((int32_t)0x80000000u);
//     }
// };
template<uint8_t Shift>
inline Fixed<Shift> numericMax(Fixed<Shift>*) {
    return Fixed<Shift>::fromRaw(0x7fffffff);
}
template<uint8_t Shift>
inline Fixed<Shift> numericLowest(Fixed<Shift>*) {
    return Fixed<Shift>::fromRaw((int32_t)0x80000000u);
}

typedef Fixed<8> _DrawUnit;

} } // namespace riscos::Base

#endif
