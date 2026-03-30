#pragma once

#include "RLib/RLib.h"

namespace riscos {
namespace Font {

using riscos::MyError;

static MyError xreadScaleFactor(int32_t& x, int32_t& y);
static MyError xcurrentFont(FontHandle& font, uint32_t& bg, uint32_t& fg, uint32_t& offset);
static MyError xreadDefn(FontHandle handle,
                        char* buffer,
                        uint32_t flags,
                        int32_t* xOut,
                        int32_t* yOut);
static MyError xreadDefnSize(FontHandle handle, uint32_t flags, uint32_t& sizeOut);
static MyError xconverttopoints(int32_t* xInOut, int32_t* yInOut);

static MyError convertToPoints(OS::Point x, OS::Point y,
                               OS::Millipoint& x, OS::Millipoint& y);

static MyError xscanString(FontHandle handle,
                            const uint8_t* str,
                            uint32_t flags,
                            int32_t* xInOut,
                            int32_t* yInOut,
                            const void* coordBlock,
                            uint32_t length,
                            uint32_t* splitOut);
static MyError xsetFont(FontHandle font);
static MyError xlistFonts(char* buffer, int32_t* context, int32_t path);

} } // namespace riscos::Font
