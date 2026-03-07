#pragma once

#include "RLib.h"
#include "FixedPoint.h"

struct Draw { // struct for Norcroft, namespace for gcc

typedef FixedPoint16_16 PrecisionUnit; // 16:16 precision
typedef FixedPoint24_8 Unit;          // 24:8 precision (translate terms)
typedef Unit TranslateUnit;           // Backward-compatible alias.

struct Matrix {
    PrecisionUnit a, b, c, d;
    Unit e, f;
};

typedef Matrix Transform; // Backward-compatible alias.

}; // namespace Draw
