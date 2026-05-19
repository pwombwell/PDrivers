#include <stddef.h>
#include <stdint.h>

#include "swis.h"

#include "OS.h"
#include "Constants.h"

#include "RLib/MessageTrans.h"

#ifndef JPEG_Info
#define JPEG_Info 0x00049980
#endif
#ifndef JPEG_PlotScaled
#define JPEG_PlotScaled 0x00049982
#endif
#ifndef JPEG_PDriverIntercept
#define JPEG_PDriverIntercept 0x00049986
#endif

extern const uint32_t SpriteType_New16bpp = 5u;
extern const uint32_t SpriteType_New32bpp = 6u;
extern const uint32_t UpCall_PDumperAction = 23u;

static const uint32_t OSChangeEnvironment_EscapeHandler = 9u;

MyError rma_claim(size_t size, void*& block)
{
    // No idea if this is necessary, but the string allocs in PDriver do this.
    size = (size + 3u) & ~3u; // word align size

    return _swix(OS_Module, _IN(0)|_IN(3)|_OUT(2), 6, size, &block);
}

MyError rma_free(const void* block)
{
    return _swix(OS_Module, _IN(0)|_IN(2), 2, block);
}

MyError OS_CallPaletteV(uint32_t logical, uint32_t type, 
                                 uint32_t &firstFlash, uint32_t &secondFlash,
                                 bool &complete)
{
    MyError err;
    uint32_t c;

    if ((err = _swix(OS_CallAVector, _INR(0,1)|_IN(4)|_IN(9)|_OUTR(2,4),
                     logical, type, 1, 35,
                     &firstFlash, &secondFlash, &c)) != nullptr)

    complete = c == 0;

    return nullptr;
}

MyError XOS_ModuleRMADesc(uint32_t& largestFree, uint32_t& totalFree)
{
    enum { ModHandReason_RMADesc = 5 };

    return _swix(OS_Module, _IN(0) | _OUTR(2,3),
                 ModHandReason_RMADesc, &largestFree, &totalFree);
}

MyError XOS_ReadEscapeState(int *escaped) {
    int psr = 0;
    MyError err = _swix(OS_ReadEscapeState, _OUT(_FLAGS), &psr);
    if (!err && escaped != nullptr) {
        *escaped = ((psr & _C) != 0) ? 1 : 0;
    }
    return err;
}


MyError XOS_ReadPalette(uint32_t logical, uint32_t type, 
                                 uint32_t &firstFlash, uint32_t &secondFlash)
{
    return _swix(OS_ReadPalette, _INR(0,1)|_OUTR(2,3), logical, type,
                 &firstFlash, &secondFlash);
}

MyError XOS_ReadMemMapInfo(uint32_t& pageSize)
{
    return _swix(OS_ReadMemMapInfo, _OUT(0), &pageSize);
}

MyError XOS_ReadUnsigned(uint32_t base, const char *text, uint32_t& value)
{
    return _swix(OS_ReadUnsigned, _INR(0,1) | _OUT(2),
                 base, text, &value);
}

MyError XWimp_ClaimFreeMemory(uint32_t reason,
                                      uint32_t& bytes_in_out,
                                      uint32_t& slot_out)
{
    return _swix(Wimp_ClaimFreeMemory, _INR(0,1) | _OUTR(1,2),
                 reason, bytes_in_out, &bytes_in_out, &slot_out);
}

MyError XOS_Byte(uint32_t *r0, uint32_t *r1, uint32_t *r2)
{
    uint32_t value0 = (r0 != nullptr) ? *r0 : 0u;
    uint32_t value1 = (r1 != nullptr) ? *r1 : 0u;
    uint32_t value2 = (r2 != nullptr) ? *r2 : 0u;
    MyError err = _swix(OS_Byte,
                                 _INR(0,2) | _OUTR(0,2),
                                 value0, value1, value2,
                                 &value0, &value1, &value2);
    if (err != nullptr)
        return err;

    if (r0 != nullptr)
        *r0 = value0;
    if (r1 != nullptr)
        *r1 = value1;
    if (r2 != nullptr)
        *r2 = value2;

    return nullptr;
}

MyError XOS_WriteI(uint32_t value) {
    return _swix((int)(OS_WriteI + (value & 0xFFu)), 0);
}

MyError XOS_ReadDynamicArea(int32_t area, void **address_out) {
    uint32_t r0 = (uint32_t)area;
    MyError err = _swix(OS_ReadDynamicArea, _IN(0) | _OUT(0), r0, &r0);
    if (!err && address_out != nullptr) {
        *address_out = (void *)(uintptr_t)r0;
    }
    return err;
}

MyError XOS_ChangeDynamicArea(int32_t area, int32_t change) {
    return _swix(OS_ChangeDynamicArea, _INR(0,1), (uint32_t)area, (uint32_t)change);
}

MyError XOS_CLI(const char *command) {
    return _swix(OS_CLI, _IN(0), command);
}

MyError XOS_UpCall(uint32_t r0, uint32_t r1, void *r2) {
    return _swix(OS_UpCall, _INR(0,2), r0, r1, r2);
}

MyError XOS_WriteC(uint32_t value) {
    return _swix(OS_WriteC, _IN(0), value);
}

MyError XOS_WriteN(const void *buffer, uint32_t len) {
    return _swix(OS_WriteN, _INR(0,1), buffer, len);
}

MyError XOS_SetColour(uint32_t flags, uint32_t colour) {
    return _swix(OS_SetColour, _INR(0,1), flags, colour);
}

MyError XFont_CurrentFont(FontHandle &font, uint32_t &bg, uint32_t &fg, uint32_t &offset) {
    uint32_t v0, v1, v2, v3;
    MyError err = _swix(Font_CurrentFont,
                                 _OUTR(0,3),
                                 &v0, &v1, &v2, &v3);
    if (err)
        return err;

    font = (FontHandle)v0;
    bg = v1;
    fg = v2;
    offset = v3;

    return nullptr;
}

MyError XOS_SpriteInitArea(Sprite::Area* area)
{
    return _swix(OS_SpriteOp, _INR(0,1), 9+256, area);
}


MyError XJPEG_PlotScaled(const void *jpeg, int32_t x, int32_t y,
                                 const int32_t *scale, uint32_t length,
                                 uint32_t flags) {
    return _swix(JPEG_PlotScaled,
                 _INR(0,5),
                 jpeg,
                 (uint32_t)x,
                 (uint32_t)y,
                 scale,
                 length,
                 flags);
}

MyError XJPEG_PDriverIntercept(uint32_t on) {
    return _swix(JPEG_PDriverIntercept, _IN(0), on);
}

MyError XOS_Word(uint32_t reason, void *block) {
    return _swix(OS_Word, _INR(0,1), reason, block);
}
