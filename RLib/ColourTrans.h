#pragma once

#include "RLib.h"

#include <stddef.h>

namespace riscos {
namespace ColourTrans {

// Allows typesafe pointers to an opaque ColourTrans block,
// which is a minimum of 12 bytes. Subclasses may be larger.
// Can be subclassed by code using inside knowledge of ColourTrans's workspace.
struct Block
{
    Block() : m_guard1(0), m_ptr(nullptr), m_guard2(0) { }

protected:
    // Do not change these three words!
    uint32_t m_guard1;
    uint8_t* m_ptr;
    uint32_t m_guard2;
};

} } // namespace riscos::ColourTrans
