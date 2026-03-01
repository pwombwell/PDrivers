// Do not include directly!
// Included by OSSpriteOp.h

enum SpriteType /*: uint16_t*/ {
    SpriteType_Old       =  0,
    SpriteType_Bpp1      =  1,
    SpriteType_Bpp2      =  2,
    SpriteType_Bpp4      =  3,
    SpriteType_Bpp8      =  4,
    SpriteType_Bpp16     =  5, // 1:5:5:5
    SpriteType_Bpp32     =  6,
    SpriteType_CMYK      =  7,
    SpriteType_Packed24  =  8,
    SpriteType_JPEG      =  9,
    SpriteType_Bpp16_565 = 10,

    SpriteType_RISCOS5   = 15
    // ...
};

// RISC OS Sprite Area header.
struct Area {
  int size;
  int spriteCount;
  int first;
  int used;
};

// RISC OS Sprite header.
struct Header {
  int size;
  char name[12];
  int width;
  int height;
  int leftBit;
  int rightBit;
  int image;
  int mask;
  OS::Mode mode;
};

// https://www.riscosopen.org/wiki/documentation/show/Sprite%20Mode%20Word
// Sprites can only store a ModeWord (inc. mode number), but APIs may
// be able to accept a ModeSpecifier.
// NYI: pre-RO3.5 getters for dpi, etc.
struct ModeWord3;
struct ModeWord5;

struct ModeWord {
    ModeWord(OS::Mode mode) : m_word(mode.toNumber()) { }
    ModeWord(uint32_t mode) : m_word(mode) { }

    typedef OS::Mode OSMode; // work around a norcroft bug
    operator OSMode() const { return OS::Mode(m_word); }

    bool isModeNumber() const { return m_word > 256; }

    bool hasWideMask() const { return (m_word >> 31) != 0; }
    SpriteType type() const { return isRO5() ? to5().type() : to3().type(); }

    uint16_t dpiH() const { return isRO5() ? to5().dpiH() : to3().dpiH(); }
    uint16_t dpiV() const { return isRO5() ? to5().dpiV() : to3().dpiV(); }

    // Note that an eigen value of 3 is considered equal to 22dpi and 23dpi.
    uint8_t eigX() const { return isRO5() ? to5().eigX() : dpiToEig(to3().dpiH()); }
    uint8_t eigY() const { return isRO5() ? to5().eigY() : dpiToEig(to3().dpiV()); }

    uint16_t modeFlags() const { return isRO5() ? to5().modeFlags() : to3().modeFlags(); }

    bool isRO5() const { return ((m_word >> 27) & 0x0f) == 0xf; }

    // The RO3/RO5-specific APIs intentionally don't check validity.
  
    static uint16_t eigToDPI(uint8_t eig) { return 180 >> (eig & 3); }
    static uint8_t dpiToEig(uint16_t dpi) { // use midpoints between values
        if (dpi >= 135) return 0;  // eg. 180dpi = eig 0.
        if (dpi >=  68) return 1;  // eg. 90dpi  = eig 1.
        if (dpi >=  34) return 2;  // eg. 45dpi  = eig 2.
        return 3; // eg. 22dpi or 23dpi = eig 3.
    }

private:
    ModeWord3 to3() const { return ModeWord3(*this); }
    ModeWord5 to5() const { return ModeWord5(*this); }

protected:
    uint32_t m_word;
};

struct ModeWord3 : ModeWord {
    ModeWord3(const ModeWord& word) : ModeWord(word) {}
    ModeWord3(const ModeWord3& word) : ModeWord(word) {}
    ModeWord3(SpriteType type, uint16_t dpiH, uint16_t dpiV)
        : ModeWord((uint32_t(type) << 27) | (uint32_t(dpiV) << 14) | dpiH << 1 | 1)
    { }

    SpriteType type() const { return SpriteType((m_word >> 27) & 0x0f); }

    uint8_t dpiH() const { return (m_word >>  1) & 0x13; }
    uint8_t dpiV() const { return (m_word >> 14) & 0x13; }

    uint16_t modeFlags() const {
        switch (type()) {
            case 7:  return 0x1000; // KYMC (CYMK little-endian)
            case 10: return 1u<<7;  // 65536 cols RGB 5:6:5 mode (not FullPalette)
            default: return 0;
        }
    }
};

struct ModeWord5 : ModeWord {
    ModeWord5(const ModeWord& word) : ModeWord(word) {}
    ModeWord5(const ModeWord5& word) : ModeWord(word) {}

    SpriteType type() const { return SpriteType((m_word >> 20) & 0x3f); }

    uint8_t eigX() const { return (m_word >> 4) & 3; }
    uint8_t eigY() const { return (m_word >> 6) & 3; }

    uint16_t dpiH() const { return eigToDPI(eigX()); }
    uint16_t dpiV() const { return eigToDPI(eigY()); }

    uint16_t modeFlags() const { return m_word & 0xff00u; }
};

struct Id {
    // Only the Op_SpriteOp::Flags can determine the underlying type for Id.
     Id(char const* name) { m_id.name = name; }
     Id(Header const* header) { m_id.header = header; }

    const char* toName() const { return m_id.name; }
    const Header* toHeader() const { return m_id.header; }

private:
    union {
    const char*   name;
    const Header* header; 
    } m_id;
};

class SpriteLocation {
public:
    SpriteLocation(uint32_t reason,
                   const OS_SpriteOp::Area* area,
                   OS_SpriteOp::Id id)
        : m_areaValue(OS_SpriteOp::Flags(reason & ~0xff))
        , m_area(area)
        , m_id(id)
    { }

    SpriteLocation(OS_SpriteOp::Flags areaValue,
                   const OS_SpriteOp::Area* area,
                   OS_SpriteOp::Id id)
        : m_areaValue(areaValue)
        , m_area(area)
        , m_id(id)
    { }

    bool isSystemSprite() const;

    // Convert any form of sprite location into a user area and poitner.
    Error* resolve();

    // Will always return if resolved, otherwise nullptr.
    Header* getHeader() const;

private:
    OS_SpriteOp::Flags          m_areaValue;
    const OS_SpriteOp::Area*    m_area;
    OS_SpriteOp::Id             m_id;
};

/// Gets and stores the result of OS_ReadSpriteInfo.
class SpriteInfo {
public:
    SpriteInfo() {}
    SpriteInfo(int width, int height, OS::Mode mode, bool hasMask)
        : m_width(width), m_height(height), m_mode(mode), m_hasMask(hasMask)
    {}

    /// Get the sprite info using the given SpriteLocation.
    Error* get(const SpriteLocation& sprite);

    int width() const { return m_width; }
    int height() const { return m_height; }
    OS::Mode mode() const { return m_mode; }
    bool hasMask() const { return m_hasMask; }

    void setWidth(int width) { m_width = width; }
    void setHeight(int height) { m_height = height; }
    void setMode(OS::Mode mode) { m_mode = mode; }
    void setHasMask(bool hasMask) { m_hasMask = hasMask; }

private:
    int m_width, m_height;
    OS::Mode m_mode;
    bool m_hasMask;
};

// Selects sprite
//
// In:      r0 - location.flags()
//          r1 - location.area()
//          r2 - location.id()
//
// Out:     r2 - header (X version only)
//
// Returns: r2 - header (non-X version only)
//
// Calls SWI OS_SpriteOp (0x2E) with R0 = 0x18

static Error* xselectSprite(const SpriteLocation& location, Header*& header);

// Reads palette size
//
// In:      r0 - location.flags()
//          r1 - location.area()
//          r2 - location.id()
//
// Out:     r3 - size
//          r4 - palette
//          r5 - mode
//
// Calls SWI OS_SpriteOp (0x2E) with R3 = -1, R0 = 0x25

static Error* xreadPaletteSize(const SpriteLocation& location, int& size, OS::SpritePalette*& palette, OS::Mode& mode);

// Reads sprite information
//
// In:      r0 - location.flags()
//          r1 - location.area()
//          r2 - location.id()
//
// Out:     r3 - width
//          r4 - height
//          r5 - mask
//          r6 - mode
//
// Calls SWI OS_SpriteOp (0x2E) with R0 = 0x28

static Error* xreadSpriteInfo(const SpriteLocation& location, 
                              int& width, int& height, bool& mask, OS::Mode& mode);

