#pragma once

#include "RLib/RLib.h"
#include "RLib/Geometry/Point.h"
#include "RLib/Geometry/Rect.h"
#include "RLib/Geometry/Offset.h"
#include "RLibX/OS.h"
#include "RLibX/Draw.h"

namespace riscos {
namespace Font {

typedef Geometry::Point<OS::Millipoint> Point;
typedef Geometry::Rect<OS::Millipoint> Rect;
typedef Geometry::Size<OS::Millipoint> Size;

struct Offset : public Geometry::Offset<OS::Millipoint> {
    typedef Geometry::Offset<OS::Millipoint> Base;

    Offset() : Base() {}
    Offset(OS::Millipoint dx, OS::Millipoint dy) : Base(dx, dy) {}
    /*explicit*/ Offset(const Base& rhs) : Base(rhs) {}

    Offset transformBy(const Draw::DimensionlessTransform& transform) const {
        int32_t x = dx.raw();
        int32_t y = dy.raw();

        return Offset(
            OS::Millipoint((int32_t)(((int64_t)transform.a.raw() * x +
                                      (int64_t)transform.c.raw() * y) >> 16)),
            OS::Millipoint((int32_t)(((int64_t)transform.b.raw() * x +
                                      (int64_t)transform.d.raw() * y) >> 16)));
    }
};

// A font matrix is not quite the same as a Draw::Matrix - the translate
// fields are in OS::Millipoints.
struct Matrix : public Draw::DimensionlessTransform {
    typedef Draw::DimensionlessTransform Base;

    OS::Millipoint e, f;

    Matrix() {}

    Matrix& operator=(const Draw::DimensionlessTransform& rhs) {
        a = rhs.a;
        b = rhs.b;
        c = rhs.c;
        d = rhs.d;
        e = OS::Millipoint(0);
        f = OS::Millipoint(0);
        return *this;
    }

    static Matrix identity() {
        Matrix matrix;
        matrix.a = Draw::TransformUnit::fromInt(1);
        matrix.b = Draw::TransformUnit::fromInt(0);
        matrix.c = Draw::TransformUnit::fromInt(0);
        matrix.d = Draw::TransformUnit::fromInt(1);
        matrix.e = OS::Millipoint(0);
        matrix.f = OS::Millipoint(0);
        return matrix;
    }

    bool isIdentity() const {
        return a == Draw::TransformUnit::fromInt(1) &&
        b.raw() == 0 &&
        c.raw() == 0 &&
        d == Draw::TransformUnit::fromInt(1) &&
        e.raw() == 0 &&
        f.raw() == 0;
    }

    Offset translation() const {
        return Offset(e, f);
    }

    void appendTransform(const Draw::DimensionlessTransform& transform) {
        Base::operator*=(transform);
    }
};

enum PaintFlag /* : uint32_t */ {
    PaintFlag_None          =      0,
    PaintFlag_Justify       =  1u<<0,
    PaintFlag_Rubout        =  1u<<1,
    PaintFlag_Mpoint        =  1u<<4,
    PaintFlag_CoordsBlk     =  1u<<5,
    PaintFlag_Matrix        =  1u<<6,
    PaintFlag_Length        =  1u<<7,
    PaintFlag_UseHandle     =  1u<<8,
    PaintFlag_Kern          =  1u<<9,
    PaintFlag_Reversed      = 1u<<10,
    PaintFlag_Blended       = 1u<<11,
    PaintFlag_16bit         = 1u<<12,
    PaintFlag_32bit         = 1u<<13,
    PaintFlag_Blendsupr     = 1u<<14
};
// DEFINE_ENUM_BITWISE_OPERATORS(PaintFlag); // Norcroft should allow this here.

// https://www.riscosopen.org/wiki/documentation/show/Font_Paint%20Block
struct PaintBlock {
    Font::Offset  space;
    Font::Offset  letter;
    Font::Rect    bbox;   // returned, if bit 18 set.
};

enum ScanStringFlag {
    ScanStringFlag_None         = 0,
    // Haven't bothered to define all of yet - use a cast

    ScanStringFlag_HasBlock     =  1u<<5, // Has a ScanStringBlock.
    ScanStringFlag_Matrix       =  1u<<6, // Has a transformation matrix.
    ScanStringFlag_Length       =  1u<<7, // String length is provided.
    ScanStringFlag_UseHandle    =  1u<<8, // R0 is initial font handle.
    ScanStringFlag_Kern         =  1u<<9, // Perform kerning.
    ScanStringFlag_Reversed     = 1u<<10, // Writing dir is right to left.

    ScanStringFlag_16bit        = 1u<<12, // Mutually exclusive with 32bit.
    ScanStringFlag_32bit        = 1u<<13, // Mutually exclusive with 32bit.

    ScanStringFlag_ReturnBBox   = 1u<<18, // Return bbox in ScanStringBlock.
    ScanStringFlag_Split        = 1u<<20  // Return number of split chars.
};
// DEFINE_ENUM_BITWISE_OPERATORS(ScanStringFlag); // Norcroft should allow this

// https://www.riscosopen.org/wiki/documentation/show/Font_ScanString%20Block
struct ScanStringBlock {
    Font::Offset  space;
    Font::Offset  letter;
    int32_t       split;  // -1 for none
    Font::Rect    bbox;   // returned, if bit 18 set.
};

// Infers flags based on params (Length & UseHandle)
MyError scanString(FontHandle handle, const uint8_t* str, size_t len,
                   Font::Offset& offset);

// Infers flags based on params (Length, UseHandle & Kerning)
MyError scanStringWithKerning(FontHandle handle, const uint8_t* str, size_t len,
                              Font::Offset& offset);

MyError scanString(FontHandle handle, const uint8_t* str, size_t len,
                   ScanStringFlag flags, const ScanStringBlock& coordBlock,
                   Font::Offset& offset);

MyError scanString(FontHandle handle, const uint8_t* str, size_t len,
                   ScanStringFlag flags,
                   Font::Offset& offset);

MyError scanString(FontHandle handle, const uint8_t* str, size_t len,
                   ScanStringFlag flags, const ScanStringBlock& coordBlock,
                   Font::Offset& offset, uint32_t& splitCount);

MyError setFont(FontHandle font);
MyError listFonts(char* buffer, int32_t* context, int32_t path);

MyError currentFont(FontHandle& font);

MyError readScaleFactor(uint32_t& x, uint32_t& y);

MyError convertToPoints(OS::Unit x, OS::Unit y,
                        OS::Millipoint& xOut, OS::Millipoint& yOut);

MyError convertToPoints(Geometry::Point<OS::Unit> p, Font::Point& pOut);
MyError convertToPoints(Geometry::Offset<OS::Unit> p, Font::Offset& pOut);

} } // namespace riscos::Font

// These shouldn't really be here - ought to work in the namespace.
// At least, they work in clang.
DEFINE_ENUM_BITWISE_OPERATORS(Font::PaintFlag);
DEFINE_ENUM_BITWISE_OPERATORS(Font::ScanStringFlag);
