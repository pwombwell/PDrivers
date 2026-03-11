#pragma once

#include "RLib.h"

struct PDriver
{
public:
    static Error* xmiscOp(uint32_t reason,
                          void* buffer,
                          uint32_t* sizeInOut,
                          uint32_t* handleInOut,
                          uint32_t* flagsInOut);
};
