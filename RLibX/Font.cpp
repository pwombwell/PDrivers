#include "Font.h"

#include "swis.h"

namespace riscos {
namespace Font {

MyError xreadScaleFactor(int32_t& x, int32_t& y)
{
    return _swix(Font_ReadScaleFactor, _OUTR(1,2), &x, &y);
}

MyError xcurrentFont(FontHandle& font, uint32_t& bg, uint32_t& fg, uint32_t& offset)
{
    return _swix(Font_CurrentFont, _OUTR(0,3), &font, &bg, &fg, &offset);
}

MyError xreadDefn(FontHandle handle,
                       char* buffer,
                       uint32_t flags,
                       int32_t* xOut,
                       int32_t* yOut)
{
    int32_t used;
    int32_t x;
    int32_t y;
    MyError err = _swix(Font_ReadDefn,
                       _IN(0) | _IN(1) | _IN(3) | _OUT(2) | _OUT(4) | _OUT(5),
                       handle, buffer, flags, &used, &x, &y);
    if (err != nullptr)
        return err;

    if (xOut != nullptr)
        *xOut = x;
    if (yOut != nullptr)
        *yOut = y;
    return nullptr;
}

MyError xreadDefnSize(FontHandle handle, uint32_t flags, uint32_t& sizeOut)
{
    return _swix(Font_ReadDefn, _IN(0) | _IN(1) | _IN(3) | _OUT(2),
                 handle, 0, flags, &sizeOut);
}

MyError Font::xconverttopoints(int32_t* xInOut, int32_t* yInOut)
{
    int32_t x = (xInOut != nullptr) ? *xInOut : 0;
    int32_t y = (yInOut != nullptr) ? *yInOut : 0;
    MyError err = _swix(Font_Converttopoints, _INR(1,2) | _OUTR(1,2),
                       x, y, &x, &y);
    if (err != nullptr)
        return err;

    if (xInOut != nullptr)
        *xInOut = x;
    if (yInOut != nullptr)
        *yInOut = y;
    return nullptr;
}

MyError xscanString(FontHandle handle,
                         const uint8_t* str,
                         uint32_t flags,
                         int32_t* xInOut,
                         int32_t* yInOut,
                         const void* coordBlock,
                         uint32_t length,
                         uint32_t* splitOut)
{
    int32_t x = (xInOut != nullptr) ? *xInOut : 0;
    int32_t y = (yInOut != nullptr) ? *yInOut : 0;
    uint32_t split = 0;
    MyError err = _swix(Font_ScanString,
                       _INR(0,6) | _OUT(3) | _OUT(4) | _OUT(7),
                       handle, str, flags, x, y, coordBlock, length,
                       &x, &y, &split);
    if (err != nullptr)
        return err;

    if (xInOut != nullptr)
        *xInOut = x;
    if (yInOut != nullptr)
        *yInOut = y;
    if (splitOut != nullptr)
        *splitOut = split;
    return nullptr;
}

MyError xsetFont(FontHandle font)
{
    return _swix(Font_SetFont, _IN(1), font);
}

MyError xlistFonts(char* buffer, int32_t* context, int32_t path)
{
    int32_t currentContext = (context != nullptr) ? *context : 0;
    char* end;
    MyError err = _swix(Font_ListFonts, _INR(1,3) | _OUT(1) | _OUT(2),
                       buffer, currentContext, path, &end, &currentContext);
    if (err != nullptr)
        return err;

    if (context != nullptr)
        *context = currentContext;
    return nullptr;
}

} } // namespace riscos::Font