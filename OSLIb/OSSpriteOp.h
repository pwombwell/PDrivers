#pragma once

#include "OS.h"

enum { OS_SpriteOp_UseMask = 8 }; // Action 

struct OS_SpriteOp { // struct for Norcroft, namespace for gcc
public:
#include "OSSpriteOpExtra.h"

typedef OS::Action Action;

enum Flags {
  Flags_SystemArea =     0,
  Flags_UserArea   = 1u<<8,
  Flags_Name       = 1u<<8,
  Flags_Ptr        = 1u<<9
};

struct Area;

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

struct Id {
  Id(char const* name) : id(name) {}
  Id(Header const* header) : id(header) {}

  const char* toName() const { return (const char*)id; }
  const Header* toHeader() const { return (const Header*)id; }

private:
  void const* id;
};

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

static Error* xselectSprite(Flags flags, Area const* area, Id id, Header*& header);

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

static Error* xreadPaletteSize(Flags flags, Area const* area, Id id, int& size, OS::SpritePalette*& palette, OS::Mode& mode);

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

static Error* xreadSpriteInfo(Flags flags, Area const* area, Id id, 
                              int& width, int& height, bool& mask, OS::Mode& mode);

}; // namespace OS_SpriteOp
