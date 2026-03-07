#pragma once

#include "RLib.h"
#include "Geometry.h"
#include "OS.h"

struct Sprite { // struct for Norcroft, namespace for gcc
public:
struct Header;

enum Type /*: uint16_t*/ {
    Type_Old       =  0,
    Type_Bpp1      =  1,
    Type_Bpp2      =  2,
    Type_Bpp4      =  3,
    Type_Bpp8      =  4,
    Type_Bpp16     =  5, // 1:5:5:5
    Type_Bpp32     =  6,
    Type_CMYK      =  7,
    Type_Packed24  =  8,
    Type_JPEG      =  9,
    Type_Bpp16_565 = 10,

    Type_RISCOS5   = 15
    // ...
};

typedef OS::ColourPair PaletteBase;

// Encapsulates a pointer to a palette (OS::ColourPair*) and its size.
class Palette {
public:
    Palette() : m_pairs(nullptr), m_entries(0) { }

    Palette(const PaletteBase* base, uint32_t entries) : m_pairs(base), m_entries(entries) { }

    Palette(const Header& sprite)
        : m_pairs((const OS::ColourPair*)((const uint8_t*)&sprite + sizeof(Header)))
        , m_entries(sprite.paletteSize() / 8)
    {
        if (!isValidPaletteSize(sprite.paletteSize()))
            invalidate();
    }

    bool isEmpty() const { return m_entries == 0; }

    const OS::ColourPair& operator[] (size_t i) const { return m_pairs[i]; };
    uint32_t size() const { return m_entries; }

    void invalidate() { m_pairs = nullptr; m_entries = 0; }

    static bool isValidPaletteSize(size_t size) {
        return size == 16*8 || size == 64*8 || size == 256*8;
    }

private:
    const OS::ColourPair*   m_pairs;
    uint32_t                m_entries;
};

struct ScaleFactor {
    uint32_t multiplierX;
    uint32_t multiplierY;
    uint32_t divisorX;
    uint32_t divisorY;
};

// RISC OS Sprite Area header (offsets relative to start of Area).
class Area {
public:
    Area() { (void)*this; }
    Area(uint32_t size) : m_size(size) { } // Does not initialise it

    Header* firstSprite() const { return (Header*)((uint8_t*)(this) + m_first); }

    // Initialise, or clear, a sprite area of given size. Any extensions block is
    // immediately after the Sprite::Area so added to the offset to first byte.
    _kernel_oserror* initialise(uint32_t size, size_t extensions = 0);

    // Initialise, or clear, a sprite area without using the OS_SpriteOp call.
    void initialiseCheekily(uint32_t size, size_t extensions = 0);

private:
    // Matches memory layout.
    uint32_t m_size;         // total size of the sprite area.
    uint32_t m_spriteCount;  // number of sprites.
    uint32_t m_first;        // offset to first sprite (usually sizeof(Area)).
    uint32_t m_used;         // offset to first free word, or used size of the area.
};

// RISC OS Sprite header (offsets relative to start of Header).
struct Header {
    bool hasPalette() const { return Palette::isValidPaletteSize(paletteSize()); }
    Palette palette() const { return Palette(*this); }

    uint8_t* imagePtr() const { return (uint8_t*)this + m_imageOffset; }
    bool hasMask() const { return m_maskOffset > 0 && m_maskOffset != m_imageOffset; }

    // Returns a pointer to a mask, or nullptr if none (mask offset == image offset).
    uint8_t* maskPtr() const { return hasMask() ? (uint8_t*)this + m_maskOffset : nullptr; }
    size_t rowBytes() const { return (m_widthWordsM1 + 1) * 4; }

    const OS::Mode& mode() const { return m_mode; }

    // Note: Width (in pixels) requires the number of bpp to be known.
    // It may be easier to use Sprite::Info.
    uint32_t width(uint8_t bpp) const { return (m_widthWordsM1*32 + m_rightBit + 1 - m_leftBit) / bpp; }
    uint32_t height() const { return m_heightM1 + 1; }

private:
    friend class Palette;
    size_t paletteSize() const { return (RLib::min(m_imageOffset,m_maskOffset)-sizeof(Header)); }

private:
    uint32_t m_next;        // Offset to next sprite.
    char     m_name[12];    // Sprite name, up to 12 characters with trailing zeroes.
    uint32_t m_widthWordsM1;// Width in words -1.
    uint32_t m_heightM1;    // Height in pixels -1.
    uint32_t m_leftBit;     // First bit used (left end of row).
    uint32_t m_rightBit;    // Last bit used (right end of row).
    uint32_t m_imageOffset; // Offset to sprite image.
    uint32_t m_maskOffset;  // Offset to mask or =imageOffset if no mask.
    OS::Mode m_mode;        // Mode sprite was defined in.
    //... any palette follows immediately after the header.
};

// Area value to add to r0 on calls to OS_SpriteOp.
enum AreaValue {
  AreaValue_System   =     0, // [=  0] System sprite area (r1) + sprite name (r2).
  AreaValue_UserName = 1u<<8, // [=256] User sprite area (r1) + sprite name (r2).
  AreaValue_UserPtr  = 1u<<9  // [=512] User sprite area (r1) + sprite ptr (r2).
};

struct Id {
    Id() { m_id.name = nullptr; } // For JobWS which takes an array.
    // Only the Op_SpriteOp::Flags can determine the underlying type for Id.
    Id(const char* name) { m_id.name = name; }
    Id(Header* header) { m_id.header = header; }

    const char* name() const { return m_id.name; }
    Header* header() const { return m_id.header; }

private:
    union {
        const char*   name;
        Header* header; 
    } m_id;
};

// Struct that contains r0, r1 and r2, for entry to many OS_SpriteOp calls.
class ResolvedSelector;
class Selector {
public:
    Selector();// : m_area(nullptr), m_id((Header*)nullptr) { }

    Selector(uint32_t reason, const void* area, const void* nameOrPtr)
        : m_areaValue(AreaValue(reason & ~0xff))
        , m_area((const Area*)(m_areaValue ? area : nullptr))
        , m_id((const char*)nameOrPtr) // any ctor would be safe.
    { }

    // Select a named sprite in the System sprite area.
    Selector(const char* name)
        : m_areaValue(AreaValue_System), m_area(nullptr), m_id(name)
    { }

    // Select a named sprite in the given sprite area.
    Selector(const Area* area, const char* name)
        : m_areaValue(AreaValue_UserName) , m_area(area), m_id(name)
    { }

    // Select a sprite by pointer in the given sprite area.
    Selector(const Area* area, Header* header)
        : m_areaValue(AreaValue_UserPtr) , m_area(area), m_id(header)
    { }

    // Select a sprite by id in the given sprite area.
    // 'reason' identifies whether id is a name or pointer.
    Selector(AreaValue areaValue, const Area* area, Id id)
        : m_areaValue(AreaValue(areaValue)), m_area(area), m_id(id)
    { }

    AreaValue areaValue() const { return m_areaValue; }
    const Area* area() const { return m_area; }
    const Id& id() const { return m_id; }

    bool isSystemSprite() const;

    // Create a new selector that points directly at a sprite in a sprite area.
    //
    // If given a system sprite area, it sets the area to the start of the
    // system sprite dynamic area.
    Error* resolve(ResolvedSelector& out) const;

protected:
    AreaValue   m_areaValue;
    const Area* m_area;
    Id          m_id;
};

// A Selector that can only point to a sprite and its sprite area directly.
//
// The layout of the sprite area must not be modified when using pointers.
class ResolvedSelector : public Selector {
public:
    ResolvedSelector() : Selector((Area*)nullptr, (Header*)nullptr) { }
    ResolvedSelector(const Area* area, Header* header)
        : Selector(area, header)
    { }

    // Will always a pointer or nullptr if it's been invalidated.
    Header* header() const { return m_id.header(); }

    // Invalidate, because the sprite area may have been modified.
    void invalidate() { m_id = Id((Header*)nullptr); }
};

/// Gets and stores the result of OS_ReadSpriteInfo.
class Info {
public:
    Info() {}
    Info(uint32_t width, uint32_t height, OS::Mode mode, bool hasMask)
        : m_size(width, height), m_mode(mode), m_hasMask(hasMask)
    {}

    /// Get the sprite info using the given Selector.
    Error* get(const Selector& sprite);

    // Return width/height in pixels (unlike the Header).
    uint32_t width() const { return m_size.width; }
    uint32_t height() const { return m_size.height; }
    const Size& size() const { return m_size; }
    OS::Mode mode() const { return m_mode; }
    bool hasMask() const { return m_hasMask; }

    void setWidth(uint32_t width) { m_size.width = width; }
    void setHeight(uint32_t height) { m_size.height = height; }
    void setSize(const Size& size) { m_size = size; }
    void setMode(OS::Mode mode) { m_mode = mode; }
    void setHasMask(bool hasMask) { m_hasMask = hasMask; }

private:
    Size    m_size;
    OS::Mode m_mode;
    bool     m_hasMask;
};

// https://www.riscosopen.org/wiki/documentation/show/Sprite%20Mode%20Word
// Sprites can only store a Sprite::ModeWord (which can contain a mode number),
// but many APIs also accept a ModeSpecifier.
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
    Type type() const { return isRO5() ? to5().type() : to3().type(); }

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
    ModeWord3(Type type, uint16_t dpiH, uint16_t dpiV)
        : ModeWord((uint32_t(type) << 27) | (uint32_t(dpiV) << 14) | dpiH << 1 | 1)
    { }

    Type type() const { return Type((m_word >> 27) & 0x0f); }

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

    Type type() const { return Type((m_word >> 20) & 0x3f); }

    uint8_t eigX() const { return (m_word >> 4) & 3; }
    uint8_t eigY() const { return (m_word >> 6) & 3; }

    uint16_t dpiH() const { return eigToDPI(eigX()); }
    uint16_t dpiV() const { return eigToDPI(eigY()); }

    uint16_t modeFlags() const { return m_word & 0xff00u; }
};

}; // namespace Sprite
