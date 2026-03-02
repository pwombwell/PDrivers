// Do not include directly!
// Included by OSSpriteOp.h


// Selects sprite
//
// In:      r0 - selector.flags()
//          r1 - selector.area()
//          r2 - selector.id()
//
// Out:     r2 - header (X version only)
//
// Returns: r2 - header (non-X version only)
//
// Calls SWI OS_SpriteOp (0x2E) with R0 = 0x18

static Error* xselectSprite(const Sprite::Selector& selector, Sprite::Header*& header);

// Reads palette size
//
// In:      r0 - selector.flags()
//          r1 - selector.area()
//          r2 - selector.id()
//
// Out:     r3 - size
//          r4 - palette
//          r5 - mode
//
// Calls SWI OS_SpriteOp (0x2E) with R3 = -1, R0 = 0x25

static Error* xreadPaletteSize(const Sprite::Selector& selector, int& size, Sprite::Palette*& palette, OS::Mode& mode);

// Reads sprite information
//
// In:      r0 - selector.flags()
//          r1 - selector.area()
//          r2 - selector.id()
//
// Out:     r3 - width
//          r4 - height
//          r5 - mask
//          r6 - mode
//
// Calls SWI OS_SpriteOp (0x2E) with R0 = 0x28

static Error* xreadSpriteInfo(const Sprite::Selector& selector, 
                              int& width, int& height, bool& mask, OS::Mode& mode);

