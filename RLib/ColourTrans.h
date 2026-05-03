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

    // ColourTrans writes the table bytes directly into this block.
    // The meaning of those bytes depends on the table format requested.
    const uint8_t* bytes() const { return reinterpret_cast<const uint8_t*>(this); }
    uint8_t* bytes() { return reinterpret_cast<uint8_t*>(this); }

    // Valid only for greyscale translation tables: source pixel value -> grey.
    const uint8_t* greyBytes() const { return bytes(); }
    uint8_t* greyBytes() { return bytes(); }

protected:
    // Do not change these three words!
    uint32_t m_guard1;
    uint8_t* m_ptr;
    uint32_t m_guard2;
};

} } // namespace riscos::ColourTrans
