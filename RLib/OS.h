#ifndef OS_H
#define OS_H

#include "RLib.h"

struct OS { // struct for Norcroft, namespace for gcc
public:

enum GCOLAction {
    GCOLAction_Source   = 0, // Dest = Source
    GCOLAction_B        = 1, // Dest = Dest OR Source
    GCOLAction_C        = 2, // Dest = Dest AND Source
    GCOLAction_D        = 3, // Dest = Dest EOR Source
    GCOLAction_NotDest  = 4, // Dest = NOT Dest
    GCOLAction_Dest     = 5, // Dest = Dest
    GCOLAction_G        = 6, // Dest = Dest AND NOT Source
    GCOLAction_H        = 7  // Dest = Dest OR NOT Source
};

#include "OSExtra.h"

typedef unsigned char Action;

struct Unit {
    Unit() : value(0) {}
    /*explicit*/ Unit(int32_t valueIn) : value(valueIn) {}

    int32_t raw() const { return value; }

    int32_t value;
};

struct Point {
    Unit x;
    Unit y;

    Point() {}
    Point(Unit xValue, Unit yValue)
        : x(xValue), y(yValue) {}
};

struct Rect {
    Unit left;
    Unit bottom;
    Unit right;
    Unit top;

    Rect() {}
    Rect(Unit leftValue, Unit bottomValue, Unit rightValue, Unit topValue)
        : left(leftValue)
        , bottom(bottomValue)
        , right(rightValue)
        , top(topValue) {}
};

// Scaling factors for plotting
struct Factors {
    int xmul;
    int ymul;
    int xdiv;
    int ydiv;
};

enum Colour {
    Colour_Black        =  0
};

struct ColourPair {
    Colour on;
    Colour off;
};

enum ModeVar {
    ModeVar_ModeFlags    =   0,
    ModeVar_NColour      =   3,
    ModeVar_XEigFactor   =   4,
    ModeVar_YEigFactor   =   5,
    ModeVar_Log2BPP      =   9, // log2(bpp). ie. log2(log2(cols))
    ModeVar_Log2BPC      =  10  // log2(bits per char).
};

enum VDUVar {
    VduExt_ModeFlags    =   0,
    VduExt_NColour      =   3,
    VduExt_XEigFactor   =   4,
    VduExt_YEigFactor   =   5,
    VduExt_Log2BPP      =   9, // log2(bpp). ie. log2(log2(cols))
    VduExt_Log2BPC      =  10, // log2(bits-per-character).
    VduExt_GPLFMD       = 151, // GCOL action for foreground col
    VduExt_GPLBMD       = 152, // GCOL action for background col
    VduExt_GFCOL        = 153, // Graphics foreground col
    VduExt_GBCOL        = 154, // Graphics background col
    VduExt_GFTint       = 157, // Graphics foreground tint
    VduExt_GBTint       = 158, // Graphics background tint
    VduExt_EndList      =  -1
};

typedef VDUVar VDUVarList;

enum VarType {
    VarType_String        =    0,
    VarType_Number        =    1,
    VarType_Macro         =    2,
    VarType_Expanded      =    3,
    VarType_LiteralString =    4,
    VarType_Code          = 0x10
};

enum HandlerType {
  HandlerType_MemoryLimit           =    0,
  HandlerType_UndefinedInstruction  =    1,
  HandlerType_PrefetchAbort         =    2,
  HandlerType_DataAbort             =    3,
  HandlerType_AddressException      =    4,
  HandlerType_OtherExceptions       =    5,
  HandlerType_Error                 =    6,
  HandlerType_CallBack              =    7,
  HandlerType_BreakPt               =    8,
  HandlerType_Escape                =    9,
  HandlerType_Event                 =  0xa,
  HandlerType_Exit                  =  0xb,
  HandlerType_UnusedSWI             =  0xc,
  HandlerType_ExceptionRegisters    =  0xd,
  HandlerType_ApplicationSpace      =  0xe,
  HandlerType_CAO                   =  0xf,
  HandlerType_UpCall                = 0x10,
  HandlerType_BackwardCompatibility = 0x11  // Never to be used
};

typedef int DynamicAreaNo;

// Gets size of system variable or checks for its existance (PRM 1-309, 5a-661)
//
// In:      r0 - var
//          r3 - context
//          r4 - varType
//
// Out:     r2 - used
//               0 if not found or, if var_type_out != 3, then NOT the number of bytes required
//               for the variable
//          r3 - contextOut (X version only)
//          r4 - varTypeOut
//
// Returns: r3 - contextOut (non-X version only)
//
// Calls SWI OS_ReadVarValSize (0x23) with R2 = 0x80000000, R1 = 0

static Error* xreadVarValSize(char const* var, int context, VarType varType, int& used, int& contextOut, VarType& varTypeOut);

// Reads a variable value (PRM 1-309, 5a-661) - Prefer OS_ReadVarValSize to read size of
// variable
//
// In:      r0 - var
//          r1 - value
//          r2 - size
//          r3 - context
//          r4 - varType
//
// Out:     r2 - used
//          r3 - contextOut (X version only)
//          r4 - varTypeOut
//
// Returns: r3 - contextOut (non-X version only)
//
// Calls SWI OS_ReadVarValSize (0x23)

static Error* xreadVarVal(char const* var, char* value, int size, int context, VarType varType, int& used, int& contextOut, VarType& varTypeOut);

// Writes a variable value
//
// In:      r0 - var
//          r1 - value
//          r2 - size
//          r3 - context
//          r4 - varType
//
// Out:     r3 - contextOut (X version only)
//          r4 - varTypeOut
//
// Returns: r3 - contextOut (non-X version only)
//
// Calls SWI OS_SetVarVal (0x24)

static Error* xsetVarVal(char const* var, void const* value, int size, int context, VarType varType, int& contextOut, VarType& varTypeOut);
static Error* xgsTrans(char const* in, char* out, int32_t& len, uint32_t flags, int& truncated);
static Error* xbinaryToDecimal(int32_t value, char* buffer, int32_t& len);
static Error* xreadEscapeState(bool& escaped);

// Reads a series of VDU variables
//
// In:      r0 - varList
//          r1 - valueList
//
// Calls SWI OS_ReadVduVariables (0x31)

static Error* xreadVduVariables(VDUVarList const* varList, int* valueList);

// Calls PaletteV vector directly and reads the palette
//
// In:      r0 - entry
//          r1 - colourType
//
// Out:     r2 - on
//          r3 - off
//          r4 - incomplete (X version only)
//
// Returns: r4 - incomplete (non-X version only)
//
// Calls SWI OS_CallAVector (0x34) with R9 = 0x23 (PaletteV), R4 = 1 (ReadEntry)

static Error* xpaletteVReadEntry(uint32_t entry, int colourType, Colour& on, Colour& off, bool& incomplete);
static Error* xreadPalette(uint32_t logical, uint32_t type, uint32_t& firstFlash, uint32_t& secondFlash);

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

static Error* xreadModeVariable(Mode mode, ModeVar var, uint32_t& varVal);
static Error* xreadModeVariable(Mode mode, ModeVar var, uint32_t& varVal, unsigned int& psrOut);
static Error* xcallAVector(uint32_t vector,
                           uint32_t* r0,
                           uint32_t* r1,
                           uint32_t* r2,
                           uint32_t* r3,
                           uint32_t* r4,
                           uint32_t* r5,
                           uint32_t* r6,
                           uint32_t* r7);

// Installs a handler
//
// In:      r0 - handlerType
//          r1 - handler
//          r2 - handle
//          r3 - buffer
//
// Out:     r1 - oldHandler (X version only)
//          r2 - oldHandle
//          r3 - oldBuffer
//
// Returns: r1 - oldHandler (non-X version only)
//
// Calls SWI OS_ChangeEnvironment (0x40)

static Error* xchangeEnvironment(HandlerType handlerType, void* handler, void** handle, void** buffer, void*& oldHandler, void**& oldHandle, void**& oldBuffer);
static Error* xchangeDynamicArea(DynamicAreaNo area, int32_t change);
static Error* xserviceCall(uint32_t code);
static Error* xcli(char const* command);
static Error* xwriteI(uint32_t value);
static Error* xaddCallBack(void* callBack, uint32_t handle);
static Error* xupCall(uint32_t r0, uint32_t r1, void* r2);
static Error* xwriteC(uint32_t value);
static Error* xwriteN(const void* buffer, uint32_t len);
static Error* xsetColour(uint32_t flags, uint32_t colour);
static Error* xword(uint32_t reason, void* block);

// Reads the space allocation of a dynamic area
//
// In:      r0 - area
//
// Out:     r0 - areaStart (X version only)
//          r1 - size
//          r2 - sizeLimit
//
// Returns: r0 - areaStart (non-X version only)
//
// Calls SWI OS_ReadDynamicArea (0x5C)

static Error* xreadDynamicArea(DynamicAreaNo area, void*& areaStart, int& size, int& sizeLimit);

}; // namespace OS

#endif
