#pragma once

#include "Core/ColTrans.h"

struct PDriverVWorkspace {
#if Medusa
    ColourTransBlock32K colourTrans32K;
#endif
};
