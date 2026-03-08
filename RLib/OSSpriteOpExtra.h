// Do not include directly!
// Included by OSSpriteOp.h

#define SpriteReason_SwitchOutputToSprite 60u

// FIXME: Where did VDUContext come from? I think this is always to restore
// sprite redirection to the previous output.
class VDUContext {
public:
    VDUContext();
    VDUContext(uint32_t reason, const Sprite::Selector& selector, OSSpriteOp::SaveArea* saveArea) {
        u.s.reason = selector.areaValue() | reason;
        u.s.area = selector.area();
        u.s.id = selector.id().name(); // either.
        u.s.saveArea = saveArea;
    }
//    VDUContext(const VDUContext& context) { copy }

    bool isUnset() const { return u.v[0] == 0; }

    void unset() { u.v[0] = 0; }
    void setRaw(uint32_t word0, uint32_t word1, uint32_t word2, uint32_t word3) {
        u.v[0] = word0;
        u.v[1] = word1;
        u.v[2] = word2;
        u.v[3] = word3;
    }

    // Set default "output directed to screen" parameters.
    // Does not change redirection (use restore()).
    void setToScreen();

    Error* restore() const;

private:
    union {
        uint32_t v[4];
        struct {
            uint32_t                reason; // inc. AreaValue
            const Sprite::Area*     area;
            const void*             id;
            OSSpriteOp::SaveArea*   saveArea;
        } s;
    } u;
};

// Initialises sprite area
//
// In:      r0 - areaValue
//          r1 - area
//
// Calls SWI OS_SpriteOp (0x2E) with R0 = 9

static Error* xinitSpriteArea(Sprite::AreaValue areaValue, Sprite::Area* area);

// Creates sprite
//
// In:      r0 - selector.areaValue()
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
// In:      r0 - selector.areaValue()
//          r1 - selector.area()
//          r2 - selector.id()
//
// Out:     r2 - header (X version only)
//
// Returns: r2 - header (non-X version only)
//
// Calls SWI OS_SpriteOp (0x2E) with R0 = 0x18

static Error* xselectSprite(const Sprite::Selector& selector, Sprite::Header*& header);

// Deletes sprite
//
// In:      r0 - selector.areaValue()
//          r1 - selector.area()
//          r2 - selector.id()
//
// Calls SWI OS_SpriteOp (0x2E) with R0 = 0x19

static Error* xdeleteSprite(const Sprite::Selector& selector);

// Creates mask
//
// In:      r0 - selector.areaValue()
//          r1 - selector.area()
//          r2 - selector.id()
//
// Calls SWI OS_SpriteOp (0x2E) with R0 = 0x1D

static Error* xcreateMask(const Sprite::Selector& selector);

// Puts sprite at user coordinates
//
// In:      r0 - selector.areaValue()
//          r1 - selector.area()
//          r2 - selector.id()
//          r3 - x
//          r4 - y
//          r5 - action
//
// Calls SWI OS_SpriteOp (0x2E) with R0 = 0x22

static Error* xputSpriteUserCoords(const Sprite::Selector& selector, int x, int y, OS::Action action);

// Returns any palette.
//
// Note that an invalid palette size does not return an error code.
//
// In:      r0 - selector.areaValue()
//          r1 - selector.area()
//          r2 - selector.id()
//
// Out:     r3 - palette (palette.size())
//          r4 - palette (&palette[0])
//          r5 - mode
//
// Calls SWI OS_SpriteOp (0x2E) with R3 = -1, R0 = 37 (0x25)

static Error* xreadPalette(const Sprite::Selector& selector, Sprite::Palette& palette, OS::Mode& mode);

// Reads sprite information
//
// In:      r0 - selector.areaValue()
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
// In:      r0 - selector.areaValue()
//          r1 - selector.area()
//          r2 - selector.id()
//          r3 - x
//          r4 - y
//          r6 - factors (or nullptr for 1:1)
//
// Calls SWI OS_SpriteOp (0x2E) with R0 = 0x32

static Error* xplotMaskScaled(const Sprite::Selector& selector,
                              int x, int y, OS::Factors const& factors);

static Error* xplotMaskScaled(const Sprite::Selector& selector, int x, int y);

// Switches output to sprite
//
// In:      r0 - selector.areaValue()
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
// In:      r0 - selector.areaValue()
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
