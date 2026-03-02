#pragma once

#include "OS.h"
#include "Sprite.h"

enum { OSSpriteOp_UseMask = 8 }; // Action 

struct OSSpriteOp { // struct for Norcroft, namespace for gcc
public:
typedef OS::Action Action;

typedef Sprite::AreaValue Flags;

#include "OSSpriteOpExtra.h"

// Selects sprite
//
// In:      r0 - flags
//          r1 - area
//          r2 - id
//
// Out:     r2 - header (X version only)
//
// Returns: r2 - header (non-X version only)
//
// Calls SWI OS_SpriteOp (0x2E) with R0 = 0x18

static Error* xselectSprite(Flags flags, Sprite::Area const* area, Sprite::Id id, Sprite::Header*& header);

// Reads palette size
//
// In:      r0 - flags
//          r1 - area
//          r2 - id
//
// Out:     r3 - size
//          r4 - palette
//          r5 - mode
//
// Calls SWI OS_SpriteOp (0x2E) with R3 = -1, R0 = 0x25

static Error* xreadPaletteSize(Flags flags, Sprite::Area const* area, Sprite::Id id, int& size, Sprite::Palette*& palette, OS::Mode& mode);

// Reads sprite information
//
// In:      r0 - flags
//          r1 - area
//          r2 - id
//
// Out:     r3 - width
//          r4 - height
//          r5 - mask
//          r6 - mode
//
// Calls SWI OS_SpriteOp (0x2E) with R0 = 0x28

static Error* xreadSpriteInfo(Flags flags, Sprite::Area const* area, Sprite::Id id, 
                              int& width, int& height, bool& mask, OS::Mode& mode);

}; // namespace OS_SpriteOp
