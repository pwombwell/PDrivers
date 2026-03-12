#pragma once

#include "../RLib.h"

namespace ColourTrans {
// Allows typesafe pointers to an opaque ColourTrans block.
// Subclassed by ColourTransBlock32K using inside knowledge of ColourTrans's
// workspace for 32K colour tables.
struct Block
{
};

} // namespace ColourTrans
