#include <stddef.h>
#include <string.h>

#include "Core/Constants.h"
#include "Core/Device.h"
#include "Core/Error.h"
#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/PDriver.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

extern const _kernel_oserror ErrorBlock_PrintCantThisFontPaint;

/* Intercept helper from assembler (R3 holds intercept flags). */
extern _kernel_oserror *changeintercept(CoreGlobalWorkspace *core_ws, uint32_t intercept);

enum {
    FontReason_LoseFont = 0x02u,
    FontReason_Paint = 0x06u,
    FontReason_SetFontColours = 0x12u,
    FontReason_SetPalette = 0x13u
};

static const int32_t kDefaultMatrix[6] = {65536, 0, 0, 65536, 0, 0};
static const uint32_t kFontReadDefnFull = 0x4C4C5546u; /* "FULL" */
static const uint32_t kBitClear = fontpaintflag_coordsblk |
                                  fontpaintflag_matrix |
                                  fontpaintflag_length |
                                  fontpaintflag_usehandle |
                                  fontpaintflag_mpoint;

static uint32_t read_uint1_len(const uint8_t *ptr, uint32_t flags, uint32_t *len_out) {
#if UCSText
    uint32_t width = flags & (fontpaintflag_16bit | fontpaintflag_32bit);
#else
    (void)flags;
    uint32_t width = 0;
#endif
    if (width == fontpaintflag_32bit) {
        if (len_out) {
            *len_out = 4u;
        }
        return ((uint32_t)ptr[0]) |
               ((uint32_t)ptr[1] << 8) |
               ((uint32_t)ptr[2] << 16) |
               ((uint32_t)ptr[3] << 24);
    }
    if (width == fontpaintflag_16bit) {
        if (len_out) {
            *len_out = 2u;
        }
        return ((uint32_t)ptr[0]) | ((uint32_t)ptr[1] << 8);
    }
    if (len_out) {
        *len_out = 1u;
    }
    return ptr[0];
}

static uint32_t read_uint1(const uint8_t **ptr_in_out, uint32_t flags) {
    const uint8_t *ptr = *ptr_in_out;
    uint32_t len = 0;
    uint32_t val = read_uint1_len(ptr, flags, &len);
    *ptr_in_out = ptr + len;
    return val;
}

static int32_t read_int1(const uint8_t **ptr_in_out, uint32_t flags) {
#if UCSText
    uint32_t width = flags & (fontpaintflag_16bit | fontpaintflag_32bit);
#else
    (void)flags;
    uint32_t width = 0;
#endif
    const uint8_t *ptr = *ptr_in_out;
    int32_t val = 0;
    if (width == fontpaintflag_32bit) {
        val = (int32_t)(((uint32_t)ptr[0]) |
                        ((uint32_t)ptr[1] << 8) |
                        ((uint32_t)ptr[2] << 16) |
                        ((uint32_t)ptr[3] << 24));
        ptr += 4;
    } else if (width == fontpaintflag_16bit) {
        val = (int32_t)(int16_t)(((uint32_t)ptr[0]) | ((uint32_t)ptr[1] << 8));
        ptr += 2;
    } else {
        val = (int32_t)(int8_t)ptr[0];
        ptr += 1;
    }
    *ptr_in_out = ptr;
    return val;
}

static int32_t read_int3(const uint8_t **ptr_in_out, uint32_t flags) {
#if UCSText
    uint32_t width = flags & (fontpaintflag_16bit | fontpaintflag_32bit);
#else
    (void)flags;
    uint32_t width = 0;
#endif
    const uint8_t *ptr = *ptr_in_out;
    int32_t val = 0;
    if (width == fontpaintflag_32bit) {
        val = (int32_t)(((uint32_t)ptr[0]) |
                        ((uint32_t)ptr[1] << 8) |
                        ((uint32_t)ptr[2] << 16) |
                        ((uint32_t)ptr[3] << 24));
        ptr += 4;
    } else if (width == fontpaintflag_16bit) {
        val = (int32_t)(((uint32_t)ptr[0]) |
                        ((uint32_t)ptr[1] << 8) |
                        ((uint32_t)ptr[2] << 16) |
                        ((uint32_t)ptr[3] << 24));
        ptr += 4;
    } else {
        val = (int32_t)(((uint32_t)ptr[0]) |
                        ((uint32_t)ptr[1] << 8) |
                        ((uint32_t)ptr[2] << 16));
        if ((val & 0x00800000u) != 0u) {
            val |= (int32_t)0xFF000000u;
        }
        ptr += 3;
    }
    *ptr_in_out = ptr;
    return val;
}

static uint32_t read_rgb(const uint8_t **ptr_in_out, uint32_t flags) {
#if UCSText
    uint32_t width = flags & (fontpaintflag_16bit | fontpaintflag_32bit);
#else
    (void)flags;
    uint32_t width = 0;
#endif
    const uint8_t *ptr = *ptr_in_out;
    uint32_t val = 0;
    if (width == fontpaintflag_32bit) {
        val = ((uint32_t)ptr[0]) |
              ((uint32_t)ptr[1] << 8) |
              ((uint32_t)ptr[2] << 16) |
              ((uint32_t)ptr[3] << 24);
        ptr += 4;
    } else if (width == fontpaintflag_16bit) {
        uint32_t red = ptr[0];
        ptr += 2;
        uint32_t green = ptr[0];
        ptr += 1;
        uint32_t blue = ptr[0];
        ptr += 1;
        val = (blue << 24) | (green << 16) | (red << 8);
    } else {
        uint32_t red = ptr[0];
        uint32_t green = ptr[1];
        uint32_t blue = ptr[2];
        val = (blue << 24) | (green << 16) | (red << 8);
        ptr += 3;
    }
    *ptr_in_out = ptr;
    return val;
}

static const char *find_font_field(const char *text, char field) {
    if (!text) {
        return NULL;
    }
    const unsigned char *ptr = (const unsigned char *)text;
    for (;;) {
        unsigned char ch = *ptr++;
        if (ch < 32u) {
            return NULL;
        }
        if (ch != '\\') {
            continue;
        }
        ch = *ptr++;
        if (ch == (unsigned char)field) {
            return (const char *)ptr;
        }
    }
}

static int field_is_utf8(const char *field) {
    if (!field) {
        return 0;
    }
    const char *ptr = field;
    const char *ref = "utf8";
    while (*ref != '\0') {
        unsigned char ch = (unsigned char)*ptr++;
        if (ch < 32u || ch == '\\') {
            return 0;
        }
        if (ch != (unsigned char)*ref++) {
            return 0;
        }
    }
    unsigned char term = (unsigned char)*ptr;
    if (term >= 32u && term != '\\') {
        return 0;
    }
    return 1;
}

static _kernel_oserror *font_encoding_utf8(CoreGlobalWorkspace *core_ws,
                                          uint32_t font_handle,
                                          int *is_utf8_out) {
    if (is_utf8_out) {
        *is_utf8_out = 0;
    }
    if (!core_ws || !is_utf8_out) {
        return NULL;
    }

    char *buffer = (char *)&core_ws->error_buffer;
    int32_t size_x = 0;
    int32_t size_y = 0;
    _kernel_oserror *err = XFont_ReadDefn((int32_t)font_handle, buffer,
                                         kFontReadDefnFull, &size_x, &size_y);
    if (err) {
        return err;
    }

    const char *field = find_font_field(buffer, 'E');
    if (field && field_is_utf8(field)) {
        *is_utf8_out = 1;
    }
    return NULL;
}

static _kernel_oserror *readnextchar(CoreGlobalWorkspace *core_ws,
                                    uint32_t font_handle,
                                    const uint8_t **ptr_in_out,
                                    uint32_t flags,
                                    uint32_t *len_out,
                                    uint32_t *ch_out) {
    const uint8_t *ptr = *ptr_in_out;
    uint32_t len = 0;
    uint32_t ch = read_uint1_len(ptr, flags, &len);
    ptr += len;

    if (ch_out) {
        *ch_out = ch;
    }
    if (len_out) {
        *len_out = len;
    }
    *ptr_in_out = ptr;

    if (ch <= 0x7Fu) {
        return NULL;
    }

    int is_utf8 = 0;
    _kernel_oserror *err = font_encoding_utf8(core_ws, font_handle, &is_utf8);
    if (err) {
        return err;
    }
    if (!is_utf8) {
        return NULL;
    }

#if UCSText
    uint32_t width = flags & (fontpaintflag_16bit | fontpaintflag_32bit);
    if (width == fontpaintflag_32bit) {
        return NULL;
    }
    if (width == fontpaintflag_16bit) {
        if (ch < 0xD800u) {
            return NULL;
        }
        if (ch >= 0xE000u) {
            return NULL;
        }
        if (ch >= 0xDC00u) {
            if (ch_out) {
                *ch_out = 0xFFFDu;
            }
            return NULL;
        }

        uint32_t next = ((uint32_t)ptr[0]) | ((uint32_t)ptr[1] << 8);
        if (next < 0xDC00u || next >= 0xE000u) {
            if (ch_out) {
                *ch_out = 0xFFFDu;
            }
            return NULL;
        }

        ptr += 2;
        len += 2;
        *ptr_in_out = ptr;
        if (len_out) {
            *len_out = len;
        }

        ch = 0x10000u + (((ch - 0xD800u) << 10) | (next - 0xDC00u));
        if (ch_out) {
            *ch_out = ch;
        }
        return NULL;
    }

    /* UTF-8 decoding for 8-bit strings. */
    if ((ch & 0x80u) == 0u) {
        return NULL;
    }
    if ((ch & 0x40u) == 0u) {
        *ptr_in_out = ptr - 1;
        if (len_out) {
            *len_out = len - 1;
        }
        if (ch_out) {
            *ch_out = 0xFFFDu;
        }
        return NULL;
    }
    if (ch >= 0xFEu) {
        if (ch_out) {
            *ch_out = 0xFFFDu;
        }
        return NULL;
    }

    uint32_t min_value = 0x80u;
    uint32_t control_bit = 0x800u;
    uint32_t code = ch & 0x3Fu;

    for (;;) {
        uint32_t cont = ptr[0];
        if ((cont & 0xC0u) != 0x80u) {
            if (ch_out) {
                *ch_out = 0xFFFDu;
            }
            return NULL;
        }

        ptr += 1;
        len += 1;

        code = (code << 6) | (cont & 0x3Fu);
        if ((code & 0x80000000u) != 0u) {
            if (ch_out) {
                *ch_out = 0xFFFDu;
            }
            return NULL;
        }

        if ((code & control_bit) != 0u) {
            code &= ~control_bit;
            min_value = control_bit;
            control_bit <<= 5;
            continue;
        }

        if (code < min_value) {
            if (ch_out) {
                *ch_out = 0xFFFDu;
            }
            return NULL;
        }

        *ptr_in_out = ptr;
        if (len_out) {
            *len_out = len;
        }
        if (ch_out) {
            *ch_out = code;
        }
        return NULL;
    }
#else
    (void)flags;
    return NULL;
#endif
}

static _kernel_oserror *fontswi_setcolours(int32_t bg,
                                          int32_t fg,
                                          int32_t offset,
                                          CoreGlobalWorkspace *core_ws)
{
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    _kernel_oserror *err = NULL;

#if !FontColourFixes
    if (bg != -1) {
        bg &= 0xF;
    }
    if (fg != -1) {
        fg &= 0xF;
    }
#endif

    int32_t lgbpp = core_job_ws->lgbpp;
    int32_t *palette = core_job_ws->fontpalette;

    int is_256 = (lgbpp == 3);
#if Medusa
    if (!is_256 && (lgbpp == 4 || lgbpp == 5)) {
        is_256 = 1;
    }
#endif

    if (is_256) {
#if FontColourFixes
        if (fg == (int32_t)TopBit) {
            goto setcolours_offset;
        }
#else
        if (fg == -1) {
            goto setcolours_offset;
        }
#endif

        int32_t entry = palette[fg];
        if (entry == -1) {
#if FontColourFixes
            if (bg != (int32_t)TopBit) {
                err = font_bg((uint32_t)bg, core_ws);
            }
#else
            if (bg != -1) {
                err = font_bg((uint32_t)bg, core_ws);
            }
#endif
            if (!err) {
                err = font_fg((uint32_t)fg, core_ws);
            }
            goto setcolours_offset;
        }

        err = font_absfg((uint32_t)entry, core_ws);
        if (!err) {
            int32_t bg_entry = palette[16];
            err = font_absbg((uint32_t)bg_entry, core_ws);
        }
#if !FontColourFixes
        if (!err) {
            offset = palette[32];
        }
#endif
        goto setcolours_offset;
    }

    /* Non-256 colour mode handling. */
#if FontColourFixes
    if (bg != (int32_t)TopBit) {
#else
    if (bg != -1) {
#endif
        int32_t entry = palette[bg];
        if (entry != -1) {
            err = font_absbg((uint32_t)entry, core_ws);
        } else {
            err = font_bg((uint32_t)bg, core_ws);
        }
    }

    if (!err) {
#if FontColourFixes
        if (fg != (int32_t)TopBit) {
#else
        if (fg != -1) {
#endif
            int32_t use_offset = offset;
#if FontColourFixes
            if (use_offset == (int32_t)TopBit) {
                use_offset = core_job_ws->fontcoloffset;
            }
#else
            if (use_offset == -1) {
                use_offset = core_job_ws->fontcoloffset;
            }
#endif
            int32_t index = (fg + use_offset) & 0xF;
            int32_t entry = palette[index];
            if (entry != -1) {
                err = font_absfg((uint32_t)entry, core_ws);
            } else {
                err = font_fg((uint32_t)fg, core_ws);
            }
        }
    }

setcolours_offset:
    if (err) {
        return err;
    }

#if FontColourFixes
    if (offset != (int32_t)TopBit) {
        core_job_ws->fontcoloffset = (uint32_t)offset;
        err = font_coloffset(offset, core_ws);
    }
#else
    if (offset != -1) {
        core_job_ws->fontcoloffset = (uint32_t)offset;
        err = font_coloffset(offset, core_ws);
    }
#endif

    return err;
}

static uint32_t fontswi_setpalette_interpolate(uint32_t divisor,
                                               uint32_t bg_mult,
                                               uint32_t fg_mult,
                                               uint32_t bg_component,
                                               uint32_t fg_component) {
    uint32_t accum = bg_mult * bg_component;
    accum += fg_mult * fg_component;
    accum += divisor / 2u;
    return accum / divisor;
}

static _kernel_oserror *fontswi_setpalette(int32_t bg_index,
                                           int32_t fg_index,
                                           int32_t offset,
                                           uint32_t bg_rgb,
                                           uint32_t fg_rgb,
                                           CoreGlobalWorkspace *core_ws)
{
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    _kernel_oserror *err = NULL;

    bg_index &= 0xF;
    fg_index &= 0xF;
    bg_rgb &= ~0xFFu;
    fg_rgb &= ~0xFFu;

    int32_t lgbpp = core_job_ws->lgbpp;
    int32_t *palette = core_job_ws->fontpalette;

    if (lgbpp >= 3) {
        palette[fg_index] = (int32_t)fg_rgb;
        palette[16] = (int32_t)bg_rgb;
#if FontColourFixes
        core_job_ws->fontcoloffset = (uint32_t)offset;
        err = font_coloffset(offset, core_ws);
#else
        palette[32] = offset;
#endif
        return err;
    }

    palette[bg_index] = (int32_t)bg_rgb;

    int32_t steps = offset;
    if (steps < 0) {
        steps = -steps;
    }
    uint32_t divisor = (uint32_t)steps + 1u;
    uint32_t bg_mult = (uint32_t)steps;
    uint32_t fg_mult = 1u;

    int32_t index = fg_index;
    while ((int32_t)bg_mult >= 0) {
        uint32_t blue = fontswi_setpalette_interpolate(divisor, bg_mult, fg_mult,
                                                       (bg_rgb >> 24) & 0xFFu,
                                                       (fg_rgb >> 24) & 0xFFu);
        uint32_t green = fontswi_setpalette_interpolate(divisor, bg_mult, fg_mult,
                                                        (bg_rgb >> 16) & 0xFFu,
                                                        (fg_rgb >> 16) & 0xFFu);
        uint32_t red = fontswi_setpalette_interpolate(divisor, bg_mult, fg_mult,
                                                      (bg_rgb >> 8) & 0xFFu,
                                                      (fg_rgb >> 8) & 0xFFu);

        palette[index & 0xF] = (int32_t)((blue << 24) | (green << 16) | (red << 8));

        if (offset >= 0) {
            index += 1;
        } else {
            index -= 1;
        }
        fg_mult += 1u;
        if (bg_mult == 0) {
            break;
        }
        bg_mult -= 1u;
    }

    return NULL;
}

static _kernel_oserror *fontswi_setfontcolours(CoreGlobalWorkspace *core_ws,
                                              int32_t bg,
                                              int32_t fg,
                                              int32_t offset) {
    _kernel_oserror *err = checkpersistenterror(core_ws);
    if (err) {
        return err;
    }

    err = enableescapes(core_ws);
    if (!err) {
        err = vdu5_flush(core_ws);
    }

#if FontColourFixes
    if (!err) {
        bg &= 0xF;
        fg &= 0xF;
    }
#endif
    if (!err) {
        err = fontswi_setcolours(bg, fg, offset, core_ws);
    }

    {
        _kernel_oserror *escape_err = disableandcheckescapes(core_ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }
    if (err) {
        err = makepersistenterror(core_ws, err);
    }
    return err;
}

static _kernel_oserror *fontswi_setpalette_swi(CoreGlobalWorkspace *core_ws,
                                              int32_t bg_index,
                                              int32_t fg_index,
                                              int32_t offset,
                                              uint32_t bg_rgb,
                                              uint32_t fg_rgb) {
    _kernel_oserror *err = checkpersistenterror(core_ws);
    if (err) {
        return err;
    }

    err = enableescapes(core_ws);
    if (!err) {
        err = vdu5_flush(core_ws);
    }
    if (!err) {
        err = fontswi_setpalette(bg_index, fg_index, offset, bg_rgb, fg_rgb, core_ws);
    }

    {
        _kernel_oserror *escape_err = disableandcheckescapes(core_ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }
    if (err) {
        err = makepersistenterror(core_ws, err);
    }
    return err;
}

static _kernel_oserror *fontswi_losefont(FontHandle font, CoreGlobalWorkspace *core_ws)
{
    CoreJobWorkspace *saved_ws = core_ws->currentws;
    uint32_t saved_handle = core_ws->currenthandle;

    CoreJobWorkspace *job = core_ws->printjoblist;
    while (job) {
        core_ws->currentws = job;
        core_ws->currenthandle = job->jobhandle;
        _kernel_oserror *err = font_losefont(font, core_ws);
        if (err) {
            core_ws->currentws = saved_ws;
            core_ws->currenthandle = saved_handle;
            return err;
        }
        job = job->joblink;
    }

    core_ws->currentws = saved_ws;
    core_ws->currenthandle = saved_handle;
    return NULL;
}

static _kernel_oserror *fontswi_paint_nextposition(CoreGlobalWorkspace *core_ws,
                                                  const uint8_t *chunk,
                                                  uint32_t length) {
    uint32_t handle = core_ws->fontpaint_font;

    uint32_t flags = core_ws->fontpaint_flags;
#if UCSText
    flags &= (fontpaintflag_reversed | fontpaintflag_kern |
              fontpaintflag_matrix | fontpaintflag_16bit | fontpaintflag_32bit);
#else
    flags &= (fontpaintflag_reversed | fontpaintflag_kern | fontpaintflag_matrix);
#endif
    flags |= (fontpaintflag_coordsblk | fontpaintflag_usehandle | fontpaintflag_length);

    int32_t coord_block[5];
    coord_block[0] = core_ws->fontpaint_spaceaddX;
    coord_block[1] = core_ws->fontpaint_spaceaddY;
    coord_block[2] = core_ws->fontpaint_charaddX;
    coord_block[3] = core_ws->fontpaint_charaddY;
    coord_block[4] = -1;

    int32_t scan_x = BigNum;
    int32_t scan_y = BigNum;
    _kernel_oserror *err = XFont_ScanString((int32_t)handle, chunk, flags,
                                           &scan_x, &scan_y, coord_block,
                                           length, NULL);
    if (err) {
        return err;
    }

    int32_t paint_x = core_ws->fontpaint_paintxy[0];
    int32_t paint_y = core_ws->fontpaint_paintxy[1];
    core_ws->fontpaint_paintendxy[0] = paint_x + scan_x;
    core_ws->fontpaint_paintendxy[1] = paint_y + scan_y;
    return NULL;
}

static _kernel_oserror *fontswi_paint_printable(CoreGlobalWorkspace *core_ws,
                                               const uint8_t **ptr_in_out,
                                               const uint8_t *string_end,
                                               uint32_t pass) {
    const uint8_t *start = *ptr_in_out;
    const uint8_t *ptr = start;

    /* Update flags based on identity matrix. */
    const int32_t *m = core_ws->fontpaint_matrix;
    uint32_t flags = core_ws->fontpaint_initflags;
    if (m[0] == 65536 && m[1] == 0 && m[2] == 0 &&
        m[3] == 65536 && m[4] == 0 && m[5] == 0) {
        core_ws->fontpaint_flags = flags;
    } else {
        core_ws->fontpaint_flags = flags | fontpaintflag_matrix;
    }

#if UCSText
    for (;;) {
        if (string_end && ptr >= string_end) {
            break;
        }
        uint32_t ch_len = 0;
        uint32_t ch = 0;
        _kernel_oserror *err = readnextchar(core_ws,
                                           core_ws->fontpaint_font,
                                           &ptr,
                                           core_ws->fontpaint_initflags,
                                           &ch_len,
                                           &ch);
        if (err) {
            return err;
        }
        if (ch < 32u) {
            ptr -= ch_len;
            break;
        }
    }
    uint32_t length = (uint32_t)(ptr - start);
#else
    while (1) {
        if (string_end && ptr >= string_end) {
            break;
        }
        uint8_t ch = *ptr;
        if (ch < 32u) {
            break;
        }
        ptr++;
    }
    uint32_t length = (uint32_t)(ptr - start);
#endif

    _kernel_oserror *err = fontswi_paint_nextposition(core_ws, start, length);
    if (err) {
        return err;
    }

    uint32_t initflags = core_ws->fontpaint_initflags;
    if ((initflags & fontpaintflag_rubout) != 0u) {
        int32_t rubout_end = core_ws->fontpaint_ruboutbox[2];
        int32_t paint_end = core_ws->fontpaint_paintendxy[0];
        if (rubout_end > paint_end) {
            rubout_end = paint_end;
            initflags &= ~fontpaintflag_rubout;
        }
        core_ws->fontpaint_ruboutend = rubout_end;
    }

    int32_t paint_x = core_ws->fontpaint_paintxy[0];
    int32_t paint_y = core_ws->fontpaint_paintxy[1];
    err = font_paintchunk(start, paint_x, paint_y,
                          length, pass,
                          core_ws);
    if (err) {
        return err;
    }

    core_ws->fontpaint_initflags = initflags;
    core_ws->fontpaint_paintxy[0] = core_ws->fontpaint_paintendxy[0];
    core_ws->fontpaint_paintxy[1] = core_ws->fontpaint_paintendxy[1];
    core_ws->fontpaint_ruboutstart = core_ws->fontpaint_ruboutend;

    *ptr_in_out = ptr;
    return NULL;
}

static _kernel_oserror *fontswi_paint(_kernel_swi_regs *regs, CoreGlobalWorkspace *core_ws)
{
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    _kernel_oserror *err = checkpersistenterror(core_ws);
    if (err) {
        return err;
    }

    FontHandle font = regs->r[0];
    const uint8_t *string = (const uint8_t *)(uintptr_t)regs->r[1];
    uint32_t flags = regs->r[2];
    int32_t x = (int32_t)regs->r[3];
    int32_t y = (int32_t)regs->r[4];
    const int32_t *coord_block = (const int32_t *)(uintptr_t)regs->r[5];
    const int32_t *matrix = (const int32_t *)(uintptr_t)regs->r[6];
    uint32_t length = regs->r[7];
    uint32_t scan_flags = 0;
    int32_t scan_x = BigNum;
    int32_t scan_y = BigNum;
    int32_t scan_block[5] = {0, 0, 0, 0, ' '};
    uint32_t split_count = 0;
    const uint8_t *string_end = NULL;
    int32_t user_off_x = 0;
    int32_t user_off_y = 0;
    FontHandle font_handle = 0;
    uint32_t initflags = 0;

    core_ws->fontpaint_initfont = font;

    err = enableescapes(core_ws);
    if (!err) {
        err = vdu5_flush(core_ws);
    }
    if (!err) {
        err = changeintercept(core_ws, intercept_all - intercept_font);
    }
    if (err) {
        goto fontswi_paint_cleanup;
    }

    if ((flags & fontpaintflag_mpoint) != 0u) {
        int32_t px = x;
        int32_t py = y;
        err = XFont_Converttopoints(&px, &py);
        if (err) {
            goto fontswi_paint_cleanup;
        }
        x = px;
        y = py;
    }

    scan_flags = 0x140120u;
#if UCSText
    scan_flags |= flags & (fontpaintflag_16bit | fontpaintflag_32bit);
#endif
    if ((flags & fontpaintflag_kern) != 0u) {
        scan_flags |= (1u << 9);
    }

    err = XFont_ScanString(0, string, scan_flags,
                           &scan_x, &scan_y, scan_block,
                           length, &split_count);
    if (err) {
        goto fontswi_paint_cleanup;
    }
    core_ws->fontpaint_maxhoffset = scan_x;
    core_ws->fontpaint_maxvoffset = scan_y;
    core_ws->fontpaint_spacecount = (int32_t)split_count;

    if ((flags & fontpaintflag_coordsblk) != 0u) {
        core_ws->fontpaint_spaceaddX = coord_block[0];
        core_ws->fontpaint_spaceaddY = coord_block[1];
        core_ws->fontpaint_charaddX = coord_block[2];
        core_ws->fontpaint_charaddY = coord_block[3];
        if ((flags & fontpaintflag_rubout) != 0u) {
            core_ws->fontpaint_ruboutbox[0] = coord_block[4];
            core_ws->fontpaint_ruboutbox[1] = coord_block[5];
            core_ws->fontpaint_ruboutbox[2] = coord_block[6];
            core_ws->fontpaint_ruboutbox[3] = coord_block[7];
        }
    } else {
        core_ws->fontpaint_spaceaddY = 0;
        core_ws->fontpaint_charaddX = 0;
        core_ws->fontpaint_charaddY = 0;

        if ((flags & fontpaintflag_justify) == 0u) {
            core_ws->fontpaint_spaceaddX = 0;
        } else {
            int32_t justify_x = core_job_ws->oldpoint[0];
            int32_t justify_y = core_job_ws->oldpoint[1];
            err = XFont_Converttopoints(&justify_x, &justify_y);
            if (err) {
                goto fontswi_paint_cleanup;
            }

            int32_t remaining = justify_x - x;
            remaining -= core_ws->fontpaint_maxhoffset;
            int32_t spacecount = core_ws->fontpaint_spacecount;
            int32_t spaceadd = 0;
            if (spacecount != 0) {
                int32_t abs_remaining = remaining < 0 ? -remaining : remaining;
                spaceadd = abs_remaining / spacecount;
                if (remaining < 0) {
                    spaceadd = -spaceadd;
                }
            }
            core_ws->fontpaint_spaceaddX = spaceadd;
        }

        if ((flags & fontpaintflag_rubout) != 0u) {
            int32_t rubout_top_x = core_job_ws->olderpoint[0];
            int32_t rubout_top_y = core_job_ws->olderpoint[1];
            err = XFont_Converttopoints(&rubout_top_x, &rubout_top_y);
            if (err) {
                goto fontswi_paint_cleanup;
            }

            int32_t rubout_bottom_x = core_job_ws->oldestpoint[0];
            int32_t rubout_bottom_y = core_job_ws->oldestpoint[1];
            err = XFont_Converttopoints(&rubout_bottom_x, &rubout_bottom_y);
            if (err) {
                goto fontswi_paint_cleanup;
            }

            core_ws->fontpaint_ruboutbox[0] = rubout_bottom_x;
            core_ws->fontpaint_ruboutbox[1] = rubout_bottom_y;
            core_ws->fontpaint_ruboutbox[2] = rubout_top_x;
            core_ws->fontpaint_ruboutbox[3] = rubout_top_y;
        }
    }

    if ((flags & fontpaintflag_matrix) == 0u || matrix == NULL) {
        memcpy(core_ws->fontpaint_initmatrix, kDefaultMatrix,
               sizeof(core_ws->fontpaint_initmatrix));
    } else {
        memcpy(core_ws->fontpaint_initmatrix, matrix,
               sizeof(core_ws->fontpaint_initmatrix));
    }

    if ((flags & fontpaintflag_length) != 0u) {
        string_end = string + length;
    }

    user_off_x = core_job_ws->usersoffset[0];
    user_off_y = core_job_ws->usersoffset[1];
    err = XFont_Converttopoints(&user_off_x, &user_off_y);
    if (err) {
        goto fontswi_paint_cleanup;
    }

    font_handle = (flags & fontpaintflag_usehandle) != 0u ? font : 0u;
    if (font_handle == 0u) {
        uint32_t r0 = 0;
        uint32_t r1 = 0;
        uint32_t r2 = 0;
        uint32_t r3 = 0;
        err = XFont_CurrentFont(r0, r1, r2, r3);
        if (err) {
            goto fontswi_paint_cleanup;
        }
        font_handle = r0;
    }

    initflags = flags & ~kBitClear;
    x -= user_off_x;
    y -= user_off_y;

    core_ws->fontpaint_initfont = font_handle;
    core_ws->fontpaint_stringaddr = string;
    core_ws->fontpaint_initflags = initflags;
    core_ws->fontpaint_startpos[0] = x;
    core_ws->fontpaint_startpos[1] = y;

    core_ws->fontpaint_ruboutbox[0] -= user_off_x;
    core_ws->fontpaint_ruboutbox[1] -= user_off_y;
    core_ws->fontpaint_ruboutbox[2] -= user_off_x;
    core_ws->fontpaint_ruboutbox[3] -= user_off_y;

    err = font_savecolours(core_ws);
    if (!err) {
        uint32_t max_chars_minus1 = 0;
        uint32_t passes = 0;
        err = font_stringstart(&max_chars_minus1, &passes, core_ws);
        (void)max_chars_minus1;
        if (!err) {
            for (uint32_t pass = passes; pass > 0; --pass) {
                core_ws->fontpaint_font = core_ws->fontpaint_initfont;
                memcpy(core_ws->fontpaint_matrix,
                       core_ws->fontpaint_initmatrix,
                       sizeof(core_ws->fontpaint_matrix));

                err = font_passstart(pass, core_ws);
                if (err) {
                    break;
                }

                core_ws->fontpaint_ulpos = 0;
                core_ws->fontpaint_ulthick = 0;

                core_ws->fontpaint_paintxy[0] = core_ws->fontpaint_startpos[0];
                core_ws->fontpaint_paintxy[1] = core_ws->fontpaint_startpos[1];

                core_ws->fontpaint_ruboutstart = core_ws->fontpaint_ruboutbox[0];

                const uint8_t *ptr = string;
                while (1) {
                    if (string_end && ptr >= string_end) {
                        break;
                    }

#if UCSText
                    uint32_t ch_len = 0;
                    uint32_t ch = 0;
                    err = readnextchar(core_ws,
                                       core_ws->fontpaint_font,
                                       &ptr,
                                       core_ws->fontpaint_initflags,
                                       &ch_len,
                                       &ch);
                    if (err) {
                        break;
                    }
                    if (ch >= 32u) {
                        ptr -= ch_len;
                        err = fontswi_paint_printable(core_ws, &ptr, string_end, pass);
                        if (err) {
                            break;
                        }
                        continue;
                    }
#else
                    uint32_t ch = *ptr++;
                    if (ch >= 32u) {
                        ptr -= 1;
                        err = fontswi_paint_printable(core_ws, &ptr, string_end, pass);
                        if (err) {
                            break;
                        }
                        continue;
                    }
#endif

                    if (ch == 0u || ch == 10u || ch == 13u) {
                        break;
                    }
                    if (ch == 9u || ch == 11u) {
                        int32_t delta = read_int3(&ptr, core_ws->fontpaint_initflags);
                        if (ch == 11u) {
                            core_ws->fontpaint_paintxy[1] += delta;
                        } else {
                            core_ws->fontpaint_paintxy[0] += delta;
                        }
                        continue;
                    }
                    if (ch == 17u) {
                        uint32_t colour = read_uint1(&ptr, core_ws->fontpaint_initflags);
#if FontColourFixes
                        int32_t bg = (int32_t)TopBit;
                        int32_t fg = (int32_t)TopBit;
                        int32_t offset = (int32_t)TopBit;
#else
                        int32_t bg = -1;
                        int32_t fg = -1;
                        int32_t offset = -1;
#endif
                        if (colour < 128u) {
                            fg = (int32_t)(colour & 0xFu);
                        } else {
                            bg = (int32_t)(colour & 0xFu);
                        }
                        err = fontswi_setcolours(bg, fg, offset, core_ws);
                        if (err) {
                            break;
                        }
                        continue;
                    }
                    if (ch == 18u) {
                        int32_t bg = (int32_t)read_uint1(&ptr, core_ws->fontpaint_initflags);
                        int32_t fg = (int32_t)read_uint1(&ptr, core_ws->fontpaint_initflags);
                        int32_t offset = (int32_t)read_uint1(&ptr, core_ws->fontpaint_initflags);
                        bg &= 0xF;
                        fg &= 0xF;
#if FontColourFixes
                        offset = (int32_t)((int8_t)offset);
#else
                        offset &= 0xF;
#endif
                        err = fontswi_setcolours(bg, fg, offset, core_ws);
                        if (err) {
                            break;
                        }
                        continue;
                    }
                    if (ch == 19u) {
                        uint32_t bg_rgb = read_rgb(&ptr, core_ws->fontpaint_initflags);
                        err = font_absbg(bg_rgb, core_ws);
                        if (err) {
                            break;
                        }
                        uint32_t fg_rgb = read_rgb(&ptr, core_ws->fontpaint_initflags);
                        err = font_absfg(fg_rgb, core_ws);
                        if (err) {
                            break;
                        }
                        int32_t offset = (int32_t)read_uint1(&ptr, core_ws->fontpaint_initflags);
#if FontColourFixes
                        offset = (int32_t)((int8_t)offset);
#endif
                        core_job_ws->fontcoloffset = (uint32_t)offset;
                        err = font_coloffset(offset, core_ws);
                        if (err) {
                            break;
                        }
                        continue;
                    }
                    if (ch == 21u) {
                        for (;;) {
                            uint32_t val = read_uint1(&ptr, core_ws->fontpaint_initflags);
                            if (val < 32u) {
                                break;
                            }
                        }
                        continue;
                    }
                    if (ch == 25u) {
                        int32_t pos = read_int1(&ptr, core_ws->fontpaint_initflags);
                        int32_t thick = (int32_t)read_uint1(&ptr, core_ws->fontpaint_initflags);
                        core_ws->fontpaint_ulpos = pos;
                        core_ws->fontpaint_ulthick = thick;
                        continue;
                    }
                    if (ch == 26u) {
                        uint32_t new_font = read_uint1(&ptr, core_ws->fontpaint_initflags);
                        core_ws->fontpaint_font = new_font;
                        continue;
                    }
                    if (ch == 27u || ch == 28u) {
                        uintptr_t aligned = ((uintptr_t)ptr + 3u) & ~3u;
                        ptr = (const uint8_t *)aligned;
                        int32_t m0 = 0;
                        int32_t m1 = 0;
                        int32_t m2 = 0;
                        int32_t m3 = 0;
                        int32_t m4 = 0;
                        int32_t m5 = 0;
                        memcpy(&m0, ptr, 4);
                        memcpy(&m1, ptr + 4, 4);
                        memcpy(&m2, ptr + 8, 4);
                        memcpy(&m3, ptr + 12, 4);
                        if (ch == 28u) {
                            memcpy(&m4, ptr + 16, 4);
                            memcpy(&m5, ptr + 20, 4);
                            ptr += 24;
                        } else {
                            m4 = 0;
                            m5 = 0;
                            ptr += 16;
                        }
                        core_ws->fontpaint_matrix[0] = m0;
                        core_ws->fontpaint_matrix[1] = m1;
                        core_ws->fontpaint_matrix[2] = m2;
                        core_ws->fontpaint_matrix[3] = m3;
                        core_ws->fontpaint_matrix[4] = m4;
                        core_ws->fontpaint_matrix[5] = m5;
                        continue;
                    }

                    err = LookupSingle(core_ws, &ErrorBlock_PrintCantThisFontPaint);
                    break;
                }

                {
                    _kernel_oserror *pass_err = font_passend(pass, core_ws);
                    if (!err && pass_err) {
                        err = pass_err;
                    }
                }
                if (err) {
                    break;
                }
            }

            if (!err) {
                err = font_stringend(core_ws);
            }
        }
    }

    {
        _kernel_oserror *set_err = XFont_SetFont(core_ws->fontpaint_font);
        if (set_err)
            err = set_err;
    }

fontswi_paint_cleanup:
    {
        _kernel_oserror *adj_err = changeintercept(core_ws, intercept_all);
        if (!err && adj_err) {
            err = adj_err;
        }
    }
    {
        _kernel_oserror *escape_err = disableandcheckescapes(core_ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }
    if (err) {
        err = makepersistenterror(core_ws, err);
    }
    return err;
}

_kernel_oserror *PDriver_FontSWI(_kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;
    if (!core_ws || !regs) {
        return NULL;
    }

    if (core_ws->counting_pass != 0u) {
        return NULL;
    }

    _kernel_oserror *err = NULL;
    uint32_t reason = regs->r[8];

    switch (reason) {
    case FontReason_Paint:
        err = fontswi_paint(regs, core_ws);
        break;
    case FontReason_LoseFont:
        err = fontswi_losefont(regs->r[0], core_ws);
        break;
    case FontReason_SetPalette:
        err = fontswi_setpalette_swi(core_ws,
                                     (int32_t)regs->r[1],
                                     (int32_t)regs->r[2],
                                     (int32_t)regs->r[3],
                                     regs->r[4],
                                     regs->r[5]);
        break;
    case FontReason_SetFontColours:
        err = fontswi_setfontcolours(core_ws,
                                     (int32_t)regs->r[1],
                                     (int32_t)regs->r[2],
                                     (int32_t)regs->r[3]);
        break;
    default:
        err = NULL;
        break;
    }

    if (err) {
        regs->r[0] = (uint32_t)(uintptr_t)err;
    }
    return err;
}
