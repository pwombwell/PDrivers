#pragma once

#include "RLib.h"

class Draw {

typedef RLib::Unit<16> PrecisionUnit; // 16:16 precision
typedef RLib::Unit<24> TranslateUnit; // 24:08 precision

struct Transform {
    PrecisionUnit a, b, c, d;
    TranslateUnit e, f;
};

}; // namespace Draw
