#ifndef OS_H
#define OS_H

#include "RLib.h"

struct OS { // struct for Norcroft, namespace for gcc
public:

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

// Reads a series of VDU variables
//
// In:      r0 - varList
//          r1 - valueList
//
// Calls SWI OS_ReadVduVariables (0x31)

static Error* xreadVduVariables(VDUVarList const* varList, int* valueList);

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
