#ifndef CORE_OS_H
#define CORE_OS_H

#include <stdint.h>

#include "kernel.h"

#define nullptr 0

typedef int32_t FileHandle;
typedef uint32_t FontHandle;

typedef void* EnvironmentHandler[3];

struct MessageTransBlock {
    uint32_t block[4];
};

struct SharedMessages : MessageTransBlock {
    uint32_t count;
};

_kernel_oserror *rma_alloc(size_t size, void*& block);
_kernel_oserror *rma_free(void* block);

_kernel_oserror *os_putblock(FileHandle handle, void *buffer, uint32_t length);

_kernel_oserror *OS_CallPaletteV(uint32_t logical, uint32_t type, 
                                 uint32_t &firstFlash, uint32_t &secondFlash,
                                 bool &complete);

_kernel_oserror *changeEscapeHandler(EnvironmentHandler &previous);
_kernel_oserror *restoreEscapeHandler(EnvironmentHandler previous);

/* SWI wrapper declarations. Implementations can map to kernel_swi or a library. */
_kernel_oserror *XOS_ReadVarVal(const char *name, char *buffer,
                               int32_t *len, uint32_t flags);
_kernel_oserror *XOS_SetVarVal(const char *name, const char *value,
                              int32_t len, uint32_t type);
_kernel_oserror *XOS_Args(uint32_t reason, int32_t handle, uint32_t value);
_kernel_oserror *XOS_Module(uint32_t reason, void *r2, uint32_t r3, void **r2_out);
_kernel_oserror *XOS_ReadVduVariables(const int32_t *vars, int32_t *values);
_kernel_oserror *XOS_GSTrans(const char *in, char *out, int32_t *len,
                            uint32_t flags, int *truncated);
_kernel_oserror *XOS_Find(uint32_t reason, const void *name_or_handle, int32_t *handle_out);
_kernel_oserror *XOS_BGet(int32_t handle, uint8_t *byte_out, int *eof_out);
_kernel_oserror *XOS_ReadEscapeState(int *escaped);
_kernel_oserror *XOS_BinaryToDecimal(int32_t value, char *buffer, int32_t *len);
_kernel_oserror *XOS_CallAVector(uint32_t vector,
                                uint32_t *r0, uint32_t *r1, uint32_t *r2, uint32_t *r3,
                                uint32_t *r4, uint32_t *r5, uint32_t *r6, uint32_t *r7);
_kernel_oserror *XOS_ReadPalette(uint32_t logical, uint32_t type, 
                                 uint32_t &firstFlash, uint32_t &secondFlash);

_kernel_oserror *XOS_ReadModeVariable(uint32_t mode, uint32_t variable, uint32_t& value);

_kernel_oserror *XOS_Byte(uint32_t *r0, uint32_t *r1, uint32_t *r2);


_kernel_oserror *XOS_ServiceCall(uint32_t code);
_kernel_oserror *XOS_ServicePrint(bool interceptFont);
_kernel_oserror *XOS_ServicePDriverGetMessages(bool& serviced, SharedMessages*& messages);

_kernel_oserror *XOS_WriteI(uint32_t value);
_kernel_oserror *XOS_ReadDynamicArea(int32_t area, void **address_out);
_kernel_oserror *XOS_ChangeDynamicArea(int32_t area, int32_t change);
_kernel_oserror *XOS_CLI(const char *command);
_kernel_oserror *XOS_AddCallBack(void *callback, uint32_t service);
_kernel_oserror *XOS_UpCall(uint32_t r0, uint32_t r1, void *r2);
_kernel_oserror *XOS_WriteC(uint32_t value);
_kernel_oserror *XOS_WriteN(const void *buffer, uint32_t len);
_kernel_oserror *XOS_SetColour(uint32_t flags, uint32_t colour);

_kernel_oserror *XFont_ReadScaleFactor(int32_t &x, int32_t &y);
_kernel_oserror *XFont_CurrentFont(FontHandle &font, uint32_t &bg, uint32_t &fg, uint32_t &offset);
_kernel_oserror *XFont_ReadDefn(FontHandle handle, char *buffer, uint32_t flags,
                               int32_t *x_out, int32_t *y_out);
_kernel_oserror *XFont_ReadDefnSize(FontHandle handle, uint32_t flags,
                                   uint32_t *size_out);
_kernel_oserror *XFont_Converttopoints(int32_t *x_in_out, int32_t *y_in_out);
_kernel_oserror *XFont_ScanString(FontHandle handle, const uint8_t *str,
                                 uint32_t flags, int32_t *x_in_out,
                                 int32_t *y_in_out, const void *coord_block,
                                 uint32_t length, uint32_t *split_out);
_kernel_oserror *XFont_SetFont(FontHandle font);
_kernel_oserror *XFont_ListFonts(char *buffer, int32_t *context, int32_t path);

_kernel_oserror *XMakePSFont_MakeFont(FontHandle handle, const char *font_name,
                                     uint32_t r2, uint32_t r3, uint32_t r4);
_kernel_oserror *XPDriver_MiscOp(uint32_t reason, void *buffer, uint32_t *size_in_out,
                                uint32_t *handle_in_out, uint32_t *flags_in_out);

_kernel_oserror *XColourTrans_GenerateTableGetSize(const _kernel_swi_regs& regs, size_t& size);
_kernel_oserror *XColourTrans_GenerateTable(const _kernel_swi_regs& regs);

_kernel_oserror *XColourTrans_ReturnGCOLForMode(uint32_t *r0, uint32_t *r1, uint32_t *r2);
_kernel_oserror *XColourTrans_InvalidateCache(void);

_kernel_oserror *XOS_SpriteOpB4(const uint32_t (&in)[4], uint32_t (&out)[4]);
_kernel_oserror *XOS_SpriteOpB4(const uint32_t (&in)[4]);
_kernel_oserror *XOS_SpriteOpB8(const uint32_t (&in)[8], uint32_t (&out)[8]);
_kernel_oserror *XOS_SpriteOpB8(const uint32_t (&in)[8]);

_kernel_oserror *XOS_SpriteInitArea(uint32_t *ptr); // 9 + 256
_kernel_oserror *XOS_SpriteReadPalette(uint32_t *r0, uint32_t *r1, uint32_t *r2, uint32_t *r3,
                             uint32_t *r4, uint32_t *r5, uint32_t *r6, uint32_t *r7);

_kernel_oserror *XDraw_Fill(const void *path, uint32_t flags,
                           const int32_t *matrix, int32_t flatness);
_kernel_oserror *XDraw_Stroke(const void *path, uint32_t flags,
                             const int32_t *matrix, int32_t flatness,
                             int32_t thickness, const uint32_t *cap_join,
                             const uint32_t *dash);
_kernel_oserror *XMessageTrans_OpenFile(MessageTransBlock *block, const char* filename);
_kernel_oserror *XMessageTrans_CloseFile(MessageTransBlock *block);
_kernel_oserror *XMessageTrans_ErrorLookup(uint32_t *r0, uint32_t *r1, uint32_t *r2,
                                          uint32_t *r3, uint32_t *r4, uint32_t *r5,
                                          uint32_t *r6, uint32_t *r7);
_kernel_oserror *XMessageTrans_GSLookup(uint32_t *r0, uint32_t *r1, uint32_t *r2,
                                       uint32_t *r3, uint32_t *r4, uint32_t *r5,
                                       uint32_t *r6, uint32_t *r7);
_kernel_oserror *XMessageTrans_Lookup(uint32_t *r0, uint32_t *r1, uint32_t *r2,
                                     uint32_t *r3, uint32_t *r4, uint32_t *r5,
                                     uint32_t *r6, uint32_t *r7);
_kernel_oserror *XJPEG_Info(uint32_t reason, const void *jpeg, uint32_t length,
                           uint32_t *width_out, uint32_t *height_out,
                           uint32_t *flags_out, uint32_t *xdpi_out, uint32_t *ydpi_out);
_kernel_oserror *XJPEG_PlotScaled(const void *jpeg, int32_t x, int32_t y,
                                 const int32_t *scale, uint32_t length,
                                 uint32_t flags);
_kernel_oserror *XJPEG_PDriverIntercept(uint32_t on);
_kernel_oserror *XOS_Word(uint32_t reason, void *block);
_kernel_oserror *XDraw_ProcessPath(const void *path, uint32_t flags,
                                  const int32_t *matrix, uint32_t flatness,
                                  uint32_t reason_or_buffer, uint32_t *size_out);
_kernel_oserror *XPDumper_LookupError(const _kernel_oserror *err_block,
                                     const char *param0);

typedef _kernel_oserror Error;
struct OS { // struct for Norcroft, namespace for gcc
public:

struct ModeSelector;

// A Mode is also called a ModeSpecifier in RO3.5+.
// https://www.riscosopen.org/wiki/documentation/show/Mode%20Specifier
struct Mode {
  Mode() { (void)this; }
  Mode(uint32_t number) { u.number = number; }
  Mode(ModeSelector* selector) { u.selector = selector; }

  bool isNumber() const   { return u.number > 256; }
  bool isSelector() const { return !isNumber() && (u.number & 1) == 0; }
  bool isSpriteOpModeWord() const { return !isSelector(); }

  uint32_t toNumber() const { return u.number; }
  ModeSelector* toSelector() const { return u.selector; }

private:
  union {
    uint32_t number;
    ModeSelector* selector;
  } u;
};

typedef unsigned char Action;

enum Colour {
  Colour_Black        =           0
};

struct ColourPair {
  Colour on;
  Colour off;
};

struct SpritePalette {
  ColourPair entries[1];
  // Variable-length tail (DefMod '...')
};

enum ModeVar {
  ModeVar_ModeFlags    =   0,
  ModeVar_NColour      =   3,
  ModeVar_Log2BPP      =   9
};

// Reads information about a screen mode
//
// In:      r0 - mode
//          r1 - var
//
// Out:     r2 - varVal
//
// Returns: PSR (non-X version only)
//
// Calls SWI OS_ReadModeVariable (0x35)

static Error* xreadModeVariable(Mode mode, ModeVar var, int& varVal, unsigned int& psrOut);
};

// OS_SpriteOp ----------------------------------------------------------------
enum { OS_SpriteOp_UseMask = 8 }; // Action 

struct OS_SpriteOp { // struct for Norcroft, namespace for gcc
public:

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

};

#endif
