// Do not include directly!
// Included by OSSpriteOp.h

typedef uint32_t VDUContext[4];
// Restore output to previous location.
//
// In:      r0 - context[0]
//          r1 - context[1]
//          r2 - context[2]
//          r3 - context[3]
//
// Calls SWI OS_SpriteOp (0x2E).

static Error* xrestoreOutput(const VDUContext context[4]);

// Creates sprite
//
// In:      r0 - selector.flags()
//          r1 - selector.area()
//          r2 - selector.id() - must be a string.
//          r3 - createPalette
//          r4 - width
//          r5 - height
//          r6 - mode
//
// Calls SWI OS_SpriteOp (0x2E) with R0 = 0xF

static Error* xcreateSprite(const Sprite::Selector& selector, bool createPalette, int width, int height, OS::Mode mode);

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

// Puts sprite at user coordinates
//
// In:      r0 - selector.flags()
//          r1 - selector.area()
//          r2 - selector.id()
//          r3 - x
//          r4 - y
//          r5 - action
//
// Calls SWI OS_SpriteOp (0x2E) with R0 = 0x22

static Error* xputSpriteUserCoords(const Sprite::Selector& selector, int x, int y, OS::Action action);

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

                              // Plots mask scaled
//
// In:      r0 - selector.flags()
//          r1 - selector.area()
//          r2 - selector.id()
//          r3 - x
//          r4 - y
//          r5 - factors
//
// Calls SWI OS_SpriteOp (0x2E) with R0 = 0x32

static Error* xplotMaskScaled(const Sprite::Selector& selector,
                              int x, int y, OS::Factors const* factors);

// Switches output to sprite
//
// In:      r0 - selector.flags()
//          r1 - selector.area()
//          r2 - selector.id()
//          r3 - saveArea
//
// Out:     r0 - context[0]
//          r1 - context[1]
//          r2 - context[2]
//          r3 - context[3]
//
// Calls SWI OS_SpriteOp (0x2E) with R0 = 0x3C

static Error* xswitchOutputToSprite(const Sprite::Selector& selector,
                                    OSSpriteOp::SaveArea* saveArea,
                                    VDUContext& context);

// Switches output to mask
//
// In:      r0 - selector.flags()
//          r1 - selector.area()
//          r2 - selector.id()
//          r3 - saveArea
//
// Out:     r0 - context0
//          r1 - context1
//          r2 - context2
//          r3 - context3
//
// Calls SWI OS_SpriteOp (0x2E) with R0 = 0x3D

static Error* xswitchOutputToMask(const Sprite::Selector& selector,
                                  SaveArea* saveArea,
                                  VDUContext& context);
