#pragma once

#include "RLib/RLib.h"

struct PDriver
{
public:
    static MyError xmiscOp(uint32_t reason,
                          void* buffer,
                          uint32_t* sizeInOut,
                          uint32_t* handleInOut,
                          uint32_t* flagsInOut);
};
