#include "kernel.h"

#include "Font.h"

#include "swis.h"

namespace riscos {
namespace Font {

MyError readScaleFactor(uint32_t& x, uint32_t& y)
{
    return _swix(Font_ReadScaleFactor, _OUTR(1,2), &x, &y);
}

MyError convertToPoints(OS::Unit x, OS::Unit y,
                        OS::Millipoint& xOut, OS::Millipoint& yOut)
{
    return _swix(Font_Converttopoints, _INR(1,2) | _OUTR(1,2),
                 x, y, &xOut, &yOut);
}

MyError convertToPoints(Geometry::Point<OS::Unit> p, Font::Point& pOut)
{
    return _swix(Font_Converttopoints, _INR(1,2) | _OUTR(1,2),
                 p.x, p.y, &pOut.x, &pOut.y);
}

MyError convertToPoints(Geometry::Offset<OS::Unit> p, Font::Offset& pOut)
{
    return _swix(Font_Converttopoints, _INR(1,2) | _OUTR(1,2),
                 p.dx, p.dy, &pOut.dx, &pOut.dy);
}

MyError scanString(FontHandle handle, const uint8_t* str, size_t len,
                   Font::Offset& offset)
{
    const ScanStringFlag flags = ScanStringFlag_Length | ScanStringFlag_UseHandle;
    return _swix(Font_ScanString,
                 _INR(0,4) | _IN(7) | _OUTR(3,4),
                 handle, str, flags, offset.dx, offset.dy, len,
                 &offset.dx, &offset.dy);
}

MyError scanStringWithKerning(FontHandle handle, const uint8_t* str, size_t len,
                              Font::Offset& offset)
{
    const ScanStringFlag flags = ScanStringFlag_Length |
                                 ScanStringFlag_UseHandle |
                                 ScanStringFlag_Kern;
    return _swix(Font_ScanString,
                 _INR(0,4) | _IN(7) | _OUTR(3,4),
                 handle, str, flags, offset.dx, offset.dy, len,
                 &offset.dx, &offset.dy);
}

MyError scanGlyphString(FontHandle handle, const uint8_t* str, size_t len,
                        ScanStringFlag flags, Font::Offset& offset)
{
    flags |= ScanStringFlag_Length | ScanStringFlag_UseHandle;
    return _swix(Font_ScanString,
                 _INR(0,4) | _IN(7) | _OUTR(3,4),
                 handle, str, flags, offset.dx, offset.dy, len,
                 &offset.dx, &offset.dy);
}

MyError scanString(FontHandle handle, const uint8_t* str, size_t len,
                   ScanStringFlag flags, const ScanStringBlock& coordBlock,
                   Font::Offset& offset)
{
    return _swix(Font_ScanString,
                 _INR(0,5) | _IN(7) | _OUTR(3,4),
                 handle, str, flags, offset.dx, offset.dy, &coordBlock, len,
                 &offset.dx, &offset.dy);
}

MyError scanString(FontHandle handle, const uint8_t* str, size_t len,
                   ScanStringFlag flags, const ScanStringBlock& coordBlock,
                   Font::Offset& offset)
{
    return _swix(Font_ScanString,
                 _INR(0,5) | _IN(7) | _OUTR(3,4),
                 handle, str, flags, offset.dx, offset.dy, &coordBlock, len,
                 &offset.dx, &offset.dy);
}

MyError scanString(FontHandle handle, const uint8_t* str, size_t len,
                   ScanStringFlag flags, const ScanStringBlock& coordBlock,
                   Font::Offset& offset, uint32_t& splitCount)
{
    return _swix(Font_ScanString,
                 _INR(0,5) | _IN(7) | _OUTR(3,4) | _OUT(7),
                 handle, str, flags, offset.dx, offset.dy, &coordBlock, len,
                 &offset.dx, &offset.dy, &splitCount);
}

MyError setFont(FontHandle font)
{
    return _swix(Font_SetFont, _IN(0), font);
}

MyError listFonts(char* buffer, int32_t* context, int32_t path)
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

MyError readEncodingFilename(FontHandle font, char* path, uint32_t pathSize)
{
    if (pathSize == 0)
        return nullptr;

    path[0] = '\0';
    if (font == 0)
        return nullptr;

    char* end = path;
    uint32_t remaining = pathSize;
    /* _INR(0, 2) | _OUTR(1, 2), written out to avoid a Norcroft warning. */
    const uint32_t regs = 0x60000007u;
    MyError err = _swix(Font_ReadEncodingFilename,
                        regs,
                        font,
                        path,
                        pathSize,
                        &end,
                        &remaining);
    if (err != nullptr)
        return err;

    path[pathSize - 1] = '\0';
    return nullptr;
}

MyError currentFont(FontHandle& font)
{
    return _swix(Font_CurrentFont, _OUT(0), &font);
}

MyError enumerateCharacters(FontHandle font,
                            uint32_t character,
                            int32_t& nextCharacter,
                            int32_t& internalCode)
{
    return _swix(Font_EnumerateCharacters,
                 _INR(0,1) | _OUTR(1,2),
                 font,
                 character,
                 &nextCharacter,
                 &internalCode);
}

} } // namespace riscos::Font
