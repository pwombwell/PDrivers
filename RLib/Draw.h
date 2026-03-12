#pragma once

#include "RLib.h"
#include "FixedPoint.h"

struct Draw { // struct for Norcroft, namespace for gcc

typedef FixedPoint16_16 PrecisionUnit; // 16:16 precision
typedef FixedPoint24_8 Unit;           // 24:8 precision (translate)

struct Matrix {
    PrecisionUnit a, b, c, d;
    Unit e, f;

    static Matrix identity() {
        Matrix matrix;
        matrix.a = PrecisionUnit(1);
        matrix.b = PrecisionUnit(0);
        matrix.c = PrecisionUnit(0);
        matrix.d = PrecisionUnit(1);
        matrix.e = Unit(0);
        matrix.f = Unit(0);
        return matrix;
    }

    static Matrix fromRaw4(const int32_t* raw) {
        Matrix matrix;
        matrix.a = PrecisionUnit::fromRaw(raw[0]);
        matrix.b = PrecisionUnit::fromRaw(raw[1]);
        matrix.c = PrecisionUnit::fromRaw(raw[2]);
        matrix.d = PrecisionUnit::fromRaw(raw[3]);
        matrix.e = Unit(0);
        matrix.f = Unit(0);
        return matrix;
    }

    static Matrix fromRaw6(const int32_t* raw) {
        Matrix matrix;
        matrix.a = PrecisionUnit::fromRaw(raw[0]);
        matrix.b = PrecisionUnit::fromRaw(raw[1]);
        matrix.c = PrecisionUnit::fromRaw(raw[2]);
        matrix.d = PrecisionUnit::fromRaw(raw[3]);
        matrix.e = Unit::fromRaw(raw[4]);
        matrix.f = Unit::fromRaw(raw[5]);
        return matrix;
    }

    int32_t* raw()
    {
        return (int32_t*)(void*)this;
    }

    const int32_t* raw() const
    {
        return (const int32_t*)(const void*)this;
    }

    bool isIdentity() const
    {
        return a == PrecisionUnit(1) &&
               b.raw() == 0 &&
               c.raw() == 0 &&
               d == PrecisionUnit(1) &&
               e.raw() == 0 &&
               f.raw() == 0;
    }

    void setIdentity()
    {
        *this = identity();
    }
};

static Error* xfill(const void* path,
                    uint32_t flags,
                    const Matrix* matrix,
                    int32_t flatness);
static Error* xstroke(const void* path,
                      uint32_t flags,
                      const Matrix* matrix,
                      int32_t flatness,
                      int32_t thickness,
                      const uint32_t* capJoin,
                      const uint32_t* dash);
static Error* xprocessPath(const void* path,
                           uint32_t flags,
                           const Matrix* matrix,
                           uint32_t flatness,
                           uint32_t reasonOrBuffer,
                           uint32_t& sizeOut);

typedef Matrix Transform; // Backward-compatible alias.

}; // namespace Draw
