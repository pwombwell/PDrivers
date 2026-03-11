#pragma once

#include "RLib.h"

struct Font
{
public:
    static Error* xreadScaleFactor(int32_t& x, int32_t& y);
    static Error* xcurrentFont(FontHandle& font, uint32_t& bg, uint32_t& fg, uint32_t& offset);
    static Error* xreadDefn(FontHandle handle,
                            char* buffer,
                            uint32_t flags,
                            int32_t* xOut,
                            int32_t* yOut);
    static Error* xreadDefnSize(FontHandle handle, uint32_t flags, uint32_t& sizeOut);
    static Error* xconverttopoints(int32_t* xInOut, int32_t* yInOut);
    static Error* xscanString(FontHandle handle,
                              const uint8_t* str,
                              uint32_t flags,
                              int32_t* xInOut,
                              int32_t* yInOut,
                              const void* coordBlock,
                              uint32_t length,
                              uint32_t* splitOut);
    static Error* xsetFont(FontHandle font);
    static Error* xlistFonts(char* buffer, int32_t* context, int32_t path);
};
