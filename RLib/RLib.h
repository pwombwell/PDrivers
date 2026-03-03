#pragma once

#include <stddef.h>
#include <stdint.h>

#ifndef __kernel_h
typedef struct {
   int errnum;           /* error number */
   char errmess[252];    /* error message (zero terminated) */
} _kernel_oserror;
#endif

typedef _kernel_oserror Error;

#if 0
// A simple wrapper around _kernel_oserror so it can be forward-declared.
struct Error {
    Error(_kernel_oserror* e) : e(e) { }

    _kernel_oserror* e;
};
#endif

#if defined(__CC_NORCROFT)
#define nullptr 0
#ifndef INT64_MAX
typedef long long int64_t;
typedef unsigned long long uint64_t;
#endif
#endif // CC_NORCROFT

class RLib {
public:
    template<typename T>
    static const T& min(const T& x, const T& y) { return x < y ? x : y; }


    template<uint8_t Shift>
    class Unit {
    public:
        Unit() : m_v(0 << Shift) {}

        // Construct from an integer (exact).
        /*explicit*/ Unit(int32_t i) : m_v(i << Shift) {}

        // Construct from raw underlying fixed-point bits.
        static Unit fromRaw(int32_t raw) {
            Unit r;
            r.m_v = raw;
            return r;
        }

        int32_t raw() const { return m_v; }

        Unit operator-() const { return Unit::fromRaw(-m_v); }

        Unit& operator+=(const Unit& o) { m_v += o.m_v; return *this; }
        Unit& operator-=(const Unit& o) { m_v -= o.m_v; return *this; }

        Unit operator+(const Unit& o) const { Unit r(*this); r += o; return r; }
        Unit operator-(const Unit& o) const { Unit r(*this); r -= o; return r; }

    private:
        int32_t m_v;
    };
}; // namespace RLib
