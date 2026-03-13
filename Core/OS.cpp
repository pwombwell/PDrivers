#include <stddef.h>
#include <stdint.h>

#include "swis.h"

#include "Core/OS.h"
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

static const uint32_t Service_Print = 0x41u;
extern const uint32_t Service_Serviced = 0x00u;
extern const uint32_t Service_PDumperStarting = 0x66u;
extern const uint32_t Service_PDumperDying = 0x67u;
static const uint32_t Service_PDriverGetMessages = 0x78u;

extern const uint32_t OSFind_ReadFile = 0x40u;
extern const uint32_t SpriteType_New16bpp = 5u;
extern const uint32_t SpriteType_New32bpp = 6u;
extern const uint32_t UpCall_PDumperAction = 23u;

static const uint32_t OSChangeEnvironment_EscapeHandler = 9u;

static void ignore_escape_handler(void)
{
}

_kernel_oserror *rma_claim(size_t size, void*& block)
{
    // No idea if this is necessary, but the string allocs in PDriver do this.
    size = (size + 3u) & ~3u; // word align size

    return _swix(OS_Module, _IN(0)|_IN(3)|_OUT(2), 6, size, &block);
}

_kernel_oserror *rma_free(const void* block)
{
    return _swix(OS_Module, _IN(0)|_IN(2), 2, block);
}

_kernel_oserror *OS_CallPaletteV(uint32_t logical, uint32_t type, 
                                 uint32_t &firstFlash, uint32_t &secondFlash,
                                 bool &complete)
{
    _kernel_oserror *err;
    uint32_t c;

    if ((err = _swix(OS_CallAVector, _INR(0,1)|_IN(4)|_IN(9)|_OUTR(2,4),
                     logical, type, 1, 35,
                     &firstFlash, &secondFlash, &c)) != nullptr)

    complete = c == 0;

    return nullptr;
}

_kernel_oserror *changeEscapeHandler(EnvironmentHandler& prev)
{
    _kernel_oserror *err;
    uint32_t old_r1;
    uint32_t old_r2;
    uint32_t old_r3;

    if ((err = _swix(OS_ChangeEnvironment, _INR(0,3)|_OUTR(1,3),
                     OSChangeEnvironment_EscapeHandler,
                     (uintptr_t)&ignore_escape_handler, 0u, 0u,
                     &old_r1, &old_r2, &old_r3)) != nullptr)
    {
        return err;
    }

    prev[0] = (void *)(uintptr_t)old_r1;
    prev[1] = (void *)(uintptr_t)old_r2;
    prev[2] = (void *)(uintptr_t)old_r3;

    return nullptr;
}

_kernel_oserror *restoreEscapeHandler(EnvironmentHandler prev)
{
    return _swix(OS_ChangeEnvironment, _INR(0,3),
                 OSChangeEnvironment_EscapeHandler,
                 (uintptr_t)prev[0], (uintptr_t)prev[1], (uintptr_t)prev[2]);
}




_kernel_oserror *XOS_ReadVarVal(const char *name, char *buffer,
                               int32_t *len, uint32_t flags) {
    uint32_t r2 = (len != nullptr) ? (uint32_t)(*len) : 0u;
    _kernel_oserror *err = _swix(OS_ReadVarVal,
                                 _INR(0,4) | _OUT(2),
                                 uint32_t(name),
                                 uint32_t(buffer),
                                 r2,
                                 0u,
                                 flags,
                                 &r2);
    if (!err && len != nullptr) {
        *len = (int32_t)r2;
    }
    return err;
}

_kernel_oserror *XOS_SetVarVal(const char *name, const char *value,
                              int32_t len, uint32_t type) {
    return _swix(OS_SetVarVal,
                 _INR(0,4),
                 uint32_t(name),
                 uint32_t(value),
                 (uint32_t)len,
                 0u,
                 type);
}

_kernel_oserror *XOS_Args(uint32_t reason, int32_t handle, uint32_t value) {
    return _swix(OS_Args, _INR(0,2), reason, (uint32_t)handle, value);
}

_kernel_oserror *XOS_Module(uint32_t reason, void *r2, uint32_t r3, void **r2_out) {
    uint32_t r2v = uint32_t(r2);
    _kernel_oserror *err = _swix(OS_Module,
                                 _INR(0,3) | _OUT(2),
                                 reason,
                                 0u,
                                 r2v,
                                 r3,
                                 &r2v);
    if (!err && r2_out != nullptr) {
        *r2_out = (void *)(uintptr_t)r2v;
    }
    return err;
}

_kernel_oserror *XOS_ModuleRMADesc(uint32_t& largestFree, uint32_t& totalFree)
{
    enum { ModHandReason_RMADesc = 5 };

    return _swix(OS_Module, _IN(0) | _OUTR(2,3),
                 ModHandReason_RMADesc, &largestFree, &totalFree);
}


_kernel_oserror *XOS_GSTrans(const char *in, char *out, int32_t *len,
                            uint32_t flags, int *truncated) {
    uint32_t r2 = (len != nullptr) ? (uint32_t)(*len) : 0u;
    int psr = 0;
    _kernel_oserror *err = _swix(OS_GSTrans,
                                 _INR(0,3) | _OUT(2) | _OUT(_FLAGS),
                                 uint32_t(in),
                                 uint32_t(out),
                                 r2,
                                 flags,
                                 &r2,
                                 &psr);
    if (!err) {
        if (len != nullptr) {
            *len = (int32_t)r2;
        }
        if (truncated != nullptr) {
            *truncated = ((psr & _C) != 0) ? 1 : 0;
        }
    }
    return err;
}

_kernel_oserror *XOS_Find(uint32_t reason, const void *name_or_handle, int32_t *handle_out) {
    uint32_t r0 = reason;
    _kernel_oserror *err = _swix(OS_Find,
                                 _INR(0,1) | _OUT(0),
                                 r0,
                                 uint32_t(name_or_handle),
                                 &r0);
    if (!err && handle_out != nullptr) {
        *handle_out = (int32_t)r0;
    }
    return err;
}

_kernel_oserror *XOS_BGet(int32_t handle, uint8_t *byte_out, int *eof_out) {
    uint32_t r0 = 0;
    int psr = 0;
    _kernel_oserror *err = _swix(OS_BGet,
                                 _IN(0) | _OUT(0) | _OUT(_FLAGS),
                                 (uint32_t)handle,
                                 &r0,
                                 &psr);
    if (!err) {
        if (byte_out != nullptr) {
            *byte_out = (uint8_t)r0;
        }
        if (eof_out != nullptr) {
            *eof_out = ((psr & _C) != 0) ? 1 : 0;
        }
    }
    return err;
}

_kernel_oserror *XOS_ReadEscapeState(int *escaped) {
    int psr = 0;
    _kernel_oserror *err = _swix(OS_ReadEscapeState, _OUT(_FLAGS), &psr);
    if (!err && escaped != nullptr) {
        *escaped = ((psr & _C) != 0) ? 1 : 0;
    }
    return err;
}

_kernel_oserror *XOS_BinaryToDecimal(int32_t value, char *buffer, int32_t *len) {
    uint32_t r2 = (len != nullptr) ? (uint32_t)(*len) : 0u;
    _kernel_oserror *err = _swix(OS_BinaryToDecimal,
                                 _INR(0,2) | _OUT(2),
                                 (uint32_t)value,
                                 uint32_t(buffer),
                                 r2,
                                 &r2);
    if (!err && len != nullptr) {
        *len = (int32_t)r2;
    }
    return err;
}

_kernel_oserror *XOS_CallAVector(uint32_t vector,
                                uint32_t *r0, uint32_t *r1, uint32_t *r2, uint32_t *r3,
                                uint32_t *r4, uint32_t *r5, uint32_t *r6, uint32_t *r7)
{
    uint32_t v0 = (r0 != nullptr) ? *r0 : 0u;
    uint32_t v1 = (r1 != nullptr) ? *r1 : 0u;
    uint32_t v2 = (r2 != nullptr) ? *r2 : 0u;
    uint32_t v3 = (r3 != nullptr) ? *r3 : 0u;
    uint32_t v4 = (r4 != nullptr) ? *r4 : 0u;
    uint32_t v5 = (r5 != nullptr) ? *r5 : 0u;
    uint32_t v6 = (r6 != nullptr) ? *r6 : 0u;
    uint32_t v7 = (r7 != nullptr) ? *r7 : 0u;

    _kernel_oserror *err =
        _swix(OS_CallAVector,
              _INR(0,7) | _IN(9) | _OUTR(0,7),
              v0, v1, v2, v3, v4, v5, v6, v7, vector,
              &v0, &v1, &v2, &v3, &v4, &v5, &v6, &v7);
    if (err != nullptr)
        return err;

    if (r0 != nullptr)
        *r0 = v0;
    if (r1 != nullptr)
        *r1 = v1;
    if (r2 != nullptr)
        *r2 = v2;
    if (r3 != nullptr)
        *r3 = v3;
    if (r4 != nullptr)
        *r4 = v4;
    if (r5 != nullptr)
        *r5 = v5;
    if (r6 != nullptr)
        *r6 = v6;
    if (r7 != nullptr)
        *r7 = v7;

    return nullptr;
}

_kernel_oserror *XOS_ReadPalette(uint32_t logical, uint32_t type, 
                                 uint32_t &firstFlash, uint32_t &secondFlash)
{
    return _swix(OS_ReadPalette, _INR(0,1)|_OUTR(2,3), logical, type,
                 &firstFlash, &secondFlash);
}

_kernel_oserror *XOS_ReadModeVariable(uint32_t mode, uint32_t variable, uint32_t& value)
{
    return _swix(OS_ReadModeVariable, _INR(0,1)|_OUT(2),
                 mode, variable, &value);
}

_kernel_oserror *XOS_ReadMemMapInfo(uint32_t& pageSize)
{
    return _swix(OS_ReadMemMapInfo, _OUT(0), &pageSize);
}

_kernel_oserror *XOS_ReadUnsigned(uint32_t base, const char *text, uint32_t& value)
{
    return _swix(OS_ReadUnsigned, _INR(0,1) | _OUT(2),
                 base, uint32_t(text), &value);
}

_kernel_oserror *XWimp_ClaimFreeMemory(uint32_t reason,
                                      uint32_t& bytes_in_out,
                                      uint32_t& slot_out)
{
    return _swix(Wimp_ClaimFreeMemory, _INR(0,1) | _OUTR(1,2),
                 reason, bytes_in_out, &bytes_in_out, &slot_out);
}

_kernel_oserror *XOS_Byte(uint32_t *r0, uint32_t *r1, uint32_t *r2)
{
    uint32_t value0 = (r0 != nullptr) ? *r0 : 0u;
    uint32_t value1 = (r1 != nullptr) ? *r1 : 0u;
    uint32_t value2 = (r2 != nullptr) ? *r2 : 0u;
    _kernel_oserror *err = _swix(OS_Byte,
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

_kernel_oserror *XOS_ServiceCall(uint32_t code)
{
    return _swix(OS_ServiceCall, _IN(1), code);
}

_kernel_oserror *XOS_ServicePrint(bool interceptFont)
{
    // Undocumented, but Intercept.s sends r2 dependent on intercept_font, and
    // the font manager is more explicit: R2 = 0 or -1 (off or on)
    return _swix(OS_ServiceCall, _INR(1,2), Service_Print,
                 interceptFont ? -1 : 0);
}

_kernel_oserror *XOS_ServicePDriverGetMessages(bool& serviced, SharedMessages*& messages)
{
    uint32_t code;
    SharedMessages* shared;

    _kernel_oserror* err = _swix(OS_ServiceCall, _IN(1)|_OUT(1)|_OUT(3),
                                 Service_PDriverGetMessages,
                                 &code, &shared);
    if (err)
        return err;   

    serviced = code == 0;
    messages = shared;

    return err;
}

_kernel_oserror *XOS_WriteI(uint32_t value) {
    return _swix((int)(OS_WriteI + (value & 0xFFu)), 0);
}

_kernel_oserror *XOS_ReadDynamicArea(int32_t area, void **address_out) {
    uint32_t r0 = (uint32_t)area;
    _kernel_oserror *err = _swix(OS_ReadDynamicArea, _IN(0) | _OUT(0), r0, &r0);
    if (!err && address_out != nullptr) {
        *address_out = (void *)(uintptr_t)r0;
    }
    return err;
}

_kernel_oserror *XOS_ChangeDynamicArea(int32_t area, int32_t change) {
    return _swix(OS_ChangeDynamicArea, _INR(0,1), (uint32_t)area, (uint32_t)change);
}

_kernel_oserror *XOS_CLI(const char *command) {
    return _swix(OS_CLI, _IN(0), uint32_t(command));
}

_kernel_oserror *XOS_AddCallBack(void *callback, uint32_t service) {
    return _swix(OS_AddCallBack, _INR(0,1), uint32_t(callback), service);
}

_kernel_oserror *XOS_UpCall(uint32_t r0, uint32_t r1, void *r2) {
    return _swix(OS_UpCall, _INR(0,2), r0, r1, uint32_t(r2));
}

_kernel_oserror *XOS_WriteC(uint32_t value) {
    return _swix(OS_WriteC, _IN(0), value);
}

_kernel_oserror *XOS_WriteN(const void *buffer, uint32_t len) {
    return _swix(OS_WriteN, _INR(0,1), uint32_t(buffer), len);
}

_kernel_oserror *XOS_SetColour(uint32_t flags, uint32_t colour) {
    return _swix(OS_SetColour, _INR(0,1), flags, colour);
}

_kernel_oserror *XFont_ReadScaleFactor(int32_t &x, int32_t &y)
{
    uint32_t r1 = 0;
    uint32_t r2 = 0;
    _kernel_oserror *err = _swix(Font_ReadScaleFactor, _OUTR(1,2), &r1, &r2);
    if (!err) {
        x = (int32_t)r1;
        y = (int32_t)r2;
    }
    return err;
}

_kernel_oserror *XFont_CurrentFont(FontHandle &font, uint32_t &bg, uint32_t &fg, uint32_t &offset) {
    uint32_t v0, v1, v2, v3;
    _kernel_oserror *err = _swix(Font_CurrentFont,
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

_kernel_oserror *XFont_ReadDefn(FontHandle handle, char *buffer, uint32_t flags,
                               int32_t *x_out, int32_t *y_out) {
    uint32_t r2 = 0;
    uint32_t r4 = 0;
    uint32_t r5 = 0;
    _kernel_oserror *err = _swix(Font_ReadDefn,
                                 _IN(0) | _IN(1) | _IN(3) | _OUT(2) | _OUT(4) | _OUT(5),
                                 (uint32_t)handle,
                                 uint32_t(buffer),
                                 flags,
                                 &r2,
                                 &r4,
                                 &r5);
    if (!err) {
        if (x_out != nullptr) {
            *x_out = (int32_t)r4;
        }
        if (y_out != nullptr) {
            *y_out = (int32_t)r5;
        }
    }
    return err;
}

_kernel_oserror *XFont_ReadDefnSize(FontHandle handle, uint32_t flags,
                                   uint32_t *size_out)
{
    uint32_t r2 = 0;
    _kernel_oserror *err = _swix(Font_ReadDefn,
                                 _IN(0) | _IN(1) | _IN(3) | _OUT(2),
                                 (uint32_t)handle,
                                 0u,
                                 flags,
                                 &r2);
    if (!err && size_out != nullptr) {
        *size_out = r2;
    }
    return err;
}

_kernel_oserror *XFont_Converttopoints(int32_t *x_in_out, int32_t *y_in_out) {
    uint32_t r1 = (x_in_out != nullptr) ? (uint32_t)(*x_in_out) : 0u;
    uint32_t r2 = (y_in_out != nullptr) ? (uint32_t)(*y_in_out) : 0u;
    _kernel_oserror *err = _swix(Font_Converttopoints,
                                 _INR(1,2) | _OUTR(1,2),
                                 r1,
                                 r2,
                                 &r1,
                                 &r2);
    if (!err) {
        if (x_in_out != nullptr) {
            *x_in_out = (int32_t)r1;
        }
        if (y_in_out != nullptr) {
            *y_in_out = (int32_t)r2;
        }
    }
    return err;
}

_kernel_oserror *XFont_ScanString(FontHandle handle, const uint8_t *str,
                                 uint32_t flags, int32_t *x_in_out,
                                 int32_t *y_in_out, const void *coord_block,
                                 uint32_t length, uint32_t *split_out) {
    uint32_t r3 = (x_in_out != nullptr) ? (uint32_t)(*x_in_out) : 0u;
    uint32_t r4 = (y_in_out != nullptr) ? (uint32_t)(*y_in_out) : 0u;
    uint32_t r7 = 0;
    _kernel_oserror *err = _swix(Font_ScanString,
                                 _INR(0,6) | _OUT(3) | _OUT(4) | _OUT(7),
                                 (uint32_t)handle,
                                 uint32_t(str),
                                 flags,
                                 r3,
                                 r4,
                                 uint32_t(coord_block),
                                 length,
                                 &r3,
                                 &r4,
                                 &r7);
    if (!err) {
        if (x_in_out != nullptr) {
            *x_in_out = (int32_t)r3;
        }
        if (y_in_out != nullptr) {
            *y_in_out = (int32_t)r4;
        }
        if (split_out != nullptr) {
            *split_out = r7;
        }
    }
    return err;
}

_kernel_oserror *XFont_SetFont(FontHandle font) {
    return _swix(Font_SetFont, _IN(1), font);
}

_kernel_oserror *XFont_ListFonts(char *buffer, int32_t *context, int32_t path) {
    uint32_t r1 = uint32_t(buffer);
    uint32_t r2 = (context != nullptr) ? (uint32_t)(*context) : 0u;
    _kernel_oserror *err = _swix(Font_ListFonts,
                                 _INR(1,3) | _OUT(1) | _OUT(2),
                                 r1,
                                 r2,
                                 (uint32_t)path,
                                 &r1,
                                 &r2);
    if (!err && context != nullptr) {
        *context = (int32_t)r2;
    }
    return err;
}

_kernel_oserror *XMakePSFont_MakeFont(FileHandle output_handle,
                                     const char *font_name,
                                     char *return_name_buffer,
                                     uint32_t *buffer_size_in_out,
                                     uint32_t flags) {
    return MakePSFont::xmakeFont(output_handle,
                                 font_name,
                                 return_name_buffer,
                                 buffer_size_in_out,
                                 flags);
}

_kernel_oserror *XPDriver_MiscOp(uint32_t reason, void *buffer, uint32_t *size_in_out,
                                uint32_t *handle_in_out, uint32_t *flags_in_out) {
    uint32_t r2 = (size_in_out != nullptr) ? *size_in_out : 0u;
    uint32_t r3 = (handle_in_out != nullptr) ? *handle_in_out : 0u;
    uint32_t r4 = (flags_in_out != nullptr) ? *flags_in_out : 0u;
    _kernel_oserror *err = _swix(PDriver_MiscOp,
                                 _INR(0,4) | _OUT(2) | _OUT(3) | _OUT(4),
                                 reason,
                                 uint32_t(buffer),
                                 r2,
                                 r3,
                                 r4,
                                 &r2,
                                 &r3,
                                 &r4);
    if (!err) {
        if (size_in_out != nullptr) {
            *size_in_out = r2;
        }
        if (handle_in_out != nullptr) {
            *handle_in_out = r3;
        }
        if (flags_in_out != nullptr) {
            *flags_in_out = r4;
        }
    }
    return err;
}

_kernel_oserror *XColourTrans_GenerateTableGetSize(const _kernel_swi_regs& regs, uint32_t& size)
{
    return _swix(ColourTrans_GenerateTable, _INR(0,7)|_OUT(4),
                 regs.r[0], regs.r[1], regs.r[2], regs.r[3], 0,
                 regs.r[5], regs.r[6], regs.r[7], &size);
}

_kernel_oserror *XColourTrans_GenerateTable(const _kernel_swi_regs& regs)
{
    return _swix(ColourTrans_GenerateTable, _INR(0,7),
                 regs.r[0], regs.r[1], regs.r[2], regs.r[3], regs.r[4],
                 regs.r[5], regs.r[6], regs.r[7]);
}

_kernel_oserror *XColourTrans_ReturnGCOLForMode(uint32_t *r0,
                                                uint32_t *r1,
                                                uint32_t *r2)
{
    uint32_t value0 = (r0 != nullptr) ? *r0 : 0u;
    uint32_t value1 = (r1 != nullptr) ? *r1 : 0u;
    uint32_t value2 = (r2 != nullptr) ? *r2 : 0u;
    _kernel_oserror *err = _swix(ColourTrans_ReturnGCOLForMode,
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

_kernel_oserror *XColourTrans_InvalidateCache(void) {
    return _swix(ColourTrans_InvalidateCache, 0);
}

_kernel_oserror *XOS_SpriteInitArea(Sprite::Area* area)
{
    return _swix(OS_SpriteOp, _INR(0,1), 9+256, area);
}


_kernel_oserror *XDraw_Fill(const void *path, uint32_t flags,
                           const Draw::Matrix *matrix, int32_t flatness) {
    return _swix(Draw_Fill,
                 _INR(0,3),
                 uint32_t(path),
                 flags,
                 uint32_t(matrix),
                 (uint32_t)flatness);
}

_kernel_oserror *XDraw_Stroke(const void *path, uint32_t flags,
                             const Draw::Matrix *matrix, int32_t flatness,
                             int32_t thickness, const uint32_t *cap_join,
                             const uint32_t *dash) {
    return _swix(Draw_Stroke,
                 _INR(0,6),
                 uint32_t(path),
                 flags,
                 uint32_t(matrix),
                 (uint32_t)flatness,
                 (uint32_t)thickness,
                 uint32_t(cap_join),
                 uint32_t(dash));
}

_kernel_oserror *XMessageTrans_OpenFile(MessageTrans::Block *block,
                                        const char* filename)
{
    return _swix(MessageTrans_OpenFile, _INR(0,3), 
                 block, filename, nullptr);
}

_kernel_oserror *XMessageTrans_CloseFile(MessageTrans::Block *block) {
    return _swix(MessageTrans_CloseFile, _IN(0), block);
}

#if 0
_kernel_oserror *XMessageTrans_ErrorLookup(uint32_t *r0, uint32_t *r1, uint32_t *r2,
                                          uint32_t *r3, uint32_t *r4, uint32_t *r5,
                                          uint32_t *r6, uint32_t *r7) {
    return swix_inout_u8(MessageTrans_ErrorLookup, r0, r1, r2, r3, r4, r5, r6, r7);
}

_kernel_oserror *XMessageTrans_GSLookup(uint32_t *r0, uint32_t *r1, uint32_t *r2,
                                       uint32_t *r3, uint32_t *r4, uint32_t *r5,
                                       uint32_t *r6, uint32_t *r7) {
    return swix_inout_u8(MessageTrans_GSLookup, r0, r1, r2, r3, r4, r5, r6, r7);
}

_kernel_oserror *XMessageTrans_Lookup(uint32_t *r0, uint32_t *r1, uint32_t *r2,
                                     uint32_t *r3, uint32_t *r4, uint32_t *r5,
                                     uint32_t *r6, uint32_t *r7) {
    return swix_inout_u8(MessageTrans_Lookup, r0, r1, r2, r3, r4, r5, r6, r7);
}
#endif

_kernel_oserror *XJPEG_Info(uint32_t reason, const void *jpeg, uint32_t length,
                           uint32_t *width_out, uint32_t *height_out,
                           uint32_t *flags_out, uint32_t *xdpi_out, uint32_t *ydpi_out) {
    uint32_t r0 = 0;
    uint32_t r2 = 0;
    uint32_t r3 = 0;
    uint32_t r4 = 0;
    uint32_t r5 = 0;
    _kernel_oserror *err = _swix(JPEG_Info,
                                 _INR(0,2) | _OUT(0) | _OUT(2) | _OUT(3) | _OUT(4) | _OUT(5),
                                 reason,
                                 uint32_t(jpeg),
                                 length,
                                 &r0,
                                 &r2,
                                 &r3,
                                 &r4,
                                 &r5);
    if (!err) {
        if (width_out != nullptr) {
            *width_out = r2;
        }
        if (height_out != nullptr) {
            *height_out = r3;
        }
        if (flags_out != nullptr) {
            *flags_out = r0;
        }
        if (xdpi_out != nullptr) {
            *xdpi_out = r4;
        }
        if (ydpi_out != nullptr) {
            *ydpi_out = r5;
        }
    }
    return err;
}

_kernel_oserror *XJPEG_PlotScaled(const void *jpeg, int32_t x, int32_t y,
                                 const int32_t *scale, uint32_t length,
                                 uint32_t flags) {
    return _swix(JPEG_PlotScaled,
                 _INR(0,5),
                 uint32_t(jpeg),
                 (uint32_t)x,
                 (uint32_t)y,
                 uint32_t(scale),
                 length,
                 flags);
}

_kernel_oserror *XJPEG_PDriverIntercept(uint32_t on) {
    return _swix(JPEG_PDriverIntercept, _IN(0), on);
}

_kernel_oserror *XOS_Word(uint32_t reason, void *block) {
    return _swix(OS_Word, _INR(0,1), reason, uint32_t(block));
}

_kernel_oserror *XDraw_ProcessPath(const void *path, uint32_t flags,
                                  const Draw::Matrix *matrix, uint32_t flatness,
                                  uint32_t reason_or_buffer, uint32_t *size_out) {
    uint32_t r5 = (size_out != nullptr) ? *size_out : 0u;
    _kernel_oserror *err = _swix(Draw_ProcessPath,
                                 _INR(0,5) | _OUT(5),
                                 uint32_t(path),
                                 flags,
                                 uint32_t(matrix),
                                 flatness,
                                 reason_or_buffer,
                                 r5,
                                 &r5);
    if (!err && size_out != nullptr) {
        *size_out = r5;
    }
    return err;
}

_kernel_oserror *XPDumper_LookupError(const _kernel_oserror *err_block,
                                     const char *param0) {
    uint32_t r0 = uint32_t(err_block);
    _kernel_oserror *err = _swix(PDumper_LookupError,
                                 _INR(0,1) | _OUT(0),
                                 r0,
                                 uint32_t(param0),
                                 &r0);
    if (err != nullptr) {
        return err;
    }
    return (_kernel_oserror *)(uintptr_t)r0;
}
