#include "PDriverPS/Font.h"

#include <stddef.h>
#include <stdint.h>

#include "Core/Colour.h"
#include "Core/Constants.h"
#include "Core/OS.h"
#include "PDriverPS/Colour.h"
#include "PDriverPS/PDriverPS.h"
#define PDRIVERPS_PRIVATE_NO_COMPAT_MACROS
#include "PDriverPS/Private.h"

extern const uint32_t ModHandReason_Claim;
extern const uint32_t PDriverMiscOp_PS_Font;
extern const uint32_t PDriverMiscOp_PS_DF;


static const char defaultfont[] = "Courier";
static const char NullString[] = "XXXX";

#if BeingDeveloped
static const char forcekerns_name[] = "PDriver$PSForceKerning";
#endif

static uint8_t lowercase_ascii(uint8_t ch) {
    if (ch >= 'A' && ch <= 'Z') {
        return (uint8_t)(ch + ('a' - 'A'));
    }
    return ch;
}

/* Locate the start of a \letter escape sequence in a control-terminated string.
 * Entry: text_in_out points to the start of the string, letter is the target.
 * Exit: 0 on success with text_in_out updated to first char after the escape,
 *       nonzero on failure with text_in_out pointing past terminator.
 */
int font_locateescape(const char **text_in_out, char letter) {
    const unsigned char *ptr = (const unsigned char *)(*text_in_out);

    for (;;) {
        unsigned char ch = *ptr++;

    check_char:
        if (ch < 32) {
            *text_in_out = (const char *)ptr;
            return -1;
        }
        if (ch != '\\') {
            continue;
        }

        ch = *ptr++;
        if (ch == (unsigned char)letter) {
            *text_in_out = (const char *)ptr;
            return 0;
        }
        goto check_char;
    }
}

/* Locate the NAME portion of a font name. */
int font_locatename(const char **name_in_out) {
    const char *start = *name_in_out;
    const char *ptr = start;

    if (font_locateescape(&ptr, 'F') == 0) {
        *name_in_out = ptr;
        return 0;
    }

    /* Not found. Get the string pointer back. */
    ptr = start;

    /* Note: the assembler compares the pointer value to '\\' rather than the
     * first byte. We mirror that behaviour here.
     */
    if ((uintptr_t)ptr == (uintptr_t)'\\') {
        *name_in_out = ptr;
        return -1;
    }

    *name_in_out = ptr;
    return 0;
}

/* Compare two strings terminated by control or backslash, caseless. */
int font_compareR4andR5(const char *lhs, const char *rhs) {
    if (lhs == NULL && rhs == NULL) {
        return 0;
    }
    if (lhs == NULL || rhs == NULL) {
        return -1;
    }

    const unsigned char *p = (const unsigned char *)lhs;
    const unsigned char *q = (const unsigned char *)rhs;

    for (;;) {
        uint8_t c0 = lowercase_ascii(*p++);
        if (c0 == '\\') {
            c0 = 0;
        }
        uint8_t c1 = lowercase_ascii(*q++);
        if (c1 == '\\') {
            c1 = 0;
        }

        if (c0 < 32 && c1 < 32) {
            return 0;
        }
        if (c0 != c1) {
            return -1;
        }
    }
}

/* Compare two font names, matching \F, \E and \M entries (caseless). */
int font_comparenames(const char *a, const char *b) {
    const char *name_a = a;
    if (font_locatename(&name_a) != 0) {
        return -1;
    }
    const char *name_b = b;
    if (font_locatename(&name_b) != 0) {
        return -1;
    }
    if (font_compareR4andR5(name_a, name_b) != 0) {
        return -1;
    }

    const char *enc_a = a;
    if (font_locateescape(&enc_a, 'E') != 0) {
        enc_a = NULL;
    }
    const char *enc_b = b;
    if (font_locateescape(&enc_b, 'E') != 0) {
        enc_b = NULL;
    }
    if (font_compareR4andR5(enc_a, enc_b) != 0) {
        return -1;
    }

    const char *mat_a = a;
    if (font_locateescape(&mat_a, 'M') != 0) {
        mat_a = NULL;
    }
    const char *mat_b = b;
    if (font_locateescape(&mat_b, 'M') != 0) {
        mat_b = NULL;
    }
    if (font_compareR4andR5(mat_a, mat_b) != 0) {
        return -1;
    }

    return 0;
}

/* Routines to get the correct RGB value for the foreground/background font colours. */
static uint32_t font_getfgrgb(const CoreJobWorkspace *core_job_ws,
                              const PDriverPSJobWorkspace *ps_job_ws) {
    uint32_t abs = ps_job_ws->absfontcols;
    if ((abs & 2u) == 0u) {
        return ps_job_ws->fgfontrgb;
    }

    uint32_t gcol = ps_job_ws->fgfontgcol + ps_job_ws->fgfontoff;
    return gcol_lookup(gcol << 8, core_job_ws);
}

static uint32_t font_getbgrgb(const CoreJobWorkspace *core_job_ws,
                              const PDriverPSJobWorkspace *ps_job_ws) {
    uint32_t abs = ps_job_ws->absfontcols;
    if ((abs & 1u) == 0u) {
        return ps_job_ws->bgfontrgb;
    }

    uint32_t gcol = ps_job_ws->bgfontgcol;
    return gcol_lookup(gcol << 8, core_job_ws);
}

/* Subroutine to print a chunk of rubout box. */
static _kernel_oserror *font_dorubout(CoreGlobalWorkspace *core_ws,
                                    CoreJobWorkspace *core_job_ws,
                                    PDriverPSJobWorkspace *ps_job_ws,
                                    PDriverPSGlobalWorkspace *ps_ws,
                                    uint32_t bbGGRR00,
                                    int32_t left,
                                    int32_t right) {
    int32_t box_left = core_ws->fontpaint_ruboutbox[0];
    int32_t box_bottom = core_ws->fontpaint_ruboutbox[1];
    int32_t box_right = core_ws->fontpaint_ruboutbox[2];
    int32_t box_top = core_ws->fontpaint_ruboutbox[3];

    if (left < box_left) {
        left = box_left;
    }
    if (right < box_left) {
        right = box_left;
    }
    if (left > box_right) {
        left = box_right;
    }
    if (right > box_right) {
        right = box_right;
    }

    if (right <= left || box_top <= box_bottom) {
        return NULL;
    }

    _kernel_oserror *err = colour_setrealrgb(bbGGRR00, core_ws);
    if (err) {
        return err;
    }
#if PSCoordSpeedUps
    err = colour_ensure(core_ws);
    if (err) {
        return err;
    }
#endif

    err = output_coordpair(left, box_bottom, ps_ws);
    if (err) {
        return err;
    }
    err = output_coordpair(right, box_top, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("Bx fill\n", ps_ws);
}

static void invalidate_fontstack(FontHandle font,
                                 PDriverPSJobWorkspace *ps_job_ws,
                                 PDriverPSGlobalWorkspace *ps_ws) {
#if PSTextSpeedUps
    uint32_t *base = ps_job_ws->currentfonts;
    uint32_t *end = ps_job_ws->currentfontptr;
    if (end < base) {
        return;
    }

    for (uint32_t *ptr = base; ptr <= end; ++ptr) {
        if (*ptr == font) {
            *ptr = 0xFFFFFFFFu;
        }
    }
#else
    FontHandle *current = (FontHandle *)&ps_ws->globaltempws.fontPlotting.currentPSfont;
    if (*current == font) {
        *current = 0xFFFFFFFFu;
    }
#endif
}

/* Printer specific code for SWI PDriver_DeclareFont. */
_kernel_oserror *font_declare(const char *name,
                             uint32_t flags,
                             int32_t handle,
                             CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    (void)handle;
    (void)ps_ws;

#if BeingDeveloped
    int32_t len = -1;
    _kernel_oserror *dev_err = XOS_ReadVarVal(forcekerns_name, NULL, &len, 0);
    if (!dev_err && len != 0) {
        flags |= 2u;
    }
#endif

    if (name == NULL) {
        if (ps_job_ws->declaredfonts == 0xFFFFFFFFu) {
            ps_job_ws->declaredfonts = 0;
        }
#if PSDebugFont
        _kernel_oserror *err = output_immstring("% End of declared fonts\n", ps_ws);
        if (err) {
            return err;
        }
#endif
        return NULL;
    }

    size_t count = 0;
    while ((unsigned char)name[count] > ' ') {
        count++;
    }
    count++;

    size_t size = count + 8;
    void *block = NULL;
    _kernel_oserror *err = XOS_Module(ModHandReason_Claim, NULL, (uint32_t)size, &block);
    if (err) {
        return err;
    }

#if PSDebugFont
    err = output_immstring("% Declare font '", ps_ws);
    if (err) {
        return err;
    }
#endif

    uint8_t *bytes = (uint8_t *)block;
    *(uint32_t *)(bytes + 4) = flags;

    size_t idx = 0;
    while (1) {
        unsigned char ch = (unsigned char)*name++;
        if (ch <= ' ') {
            bytes[8 + idx] = 0;
            idx++;
            break;
        }
        bytes[8 + idx] = (uint8_t)ch;
#if PSDebugFont
        err = output_character((uint8_t)ch, ps_ws);
        if (err) {
            return err;
        }
#endif
        idx++;
    }

#if PSDebugFont
    err = output_immstring("'\n", ps_ws);
    if (err) {
        return err;
    }
#endif

    uint32_t head = ps_job_ws->declaredfonts;
    if (head == 0xFFFFFFFFu) {
        head = 0;
    }
    *(uint32_t *)(bytes + 0) = head;
    ps_job_ws->declaredfonts = (uint32_t)(uintptr_t)block;
    return NULL;
}

/* Invalidate any references to the font handle in the font stack. */
_kernel_oserror *font_losefont(FontHandle handle,
                              CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    if (handle == 0) {
        font_fontslost(core_ws);
        return NULL;
    }

    invalidate_fontstack(handle, ps_job_ws, ps_ws);
    ps_job_ws->fontmapping[handle] = 0;
    return NULL;
}

void font_fontslost(CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    for (int32_t idx = 255; idx >= 0; --idx) {
        invalidate_fontstack((uint32_t)idx, ps_job_ws, ps_ws);
        ps_job_ws->fontmapping[idx] = 0;
    }
}

/* The string initialisation routine. */
_kernel_oserror *font_stringstart(FontHandle handle,
                                 CoreGlobalWorkspace *core_ws,
                                 uint32_t *max_chars_minus1,
                                 uint32_t *passes) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;
#if PSDebugFont
    err = output_immstring("% font_stringstart\n", ps_ws);
    if (err) {
        return err;
    }
#endif

    if (max_chars_minus1) {
        *max_chars_minus1 = 0xFF00u;
    }

#if PSCoordSpeedUps
    uint32_t passcount = core_ws->fontpaint_initflags & fontpaintflag_rubout;
    if (passcount == 0) {
        passcount = 1;
    }
    if (passes) {
        *passes = passcount;
    }

    return ensure_textcoords(ps_job_ws, ps_ws);
#else
    uint32_t passcount = core_ws->fontpaint_flags & fontpaintflag_rubout;
    if (passcount == 0) {
        passcount = 1;
    }
    if (passes) {
        *passes = passcount;
    }

    int32_t scale_x, scale_y;
    err = XFont_ReadScaleFactor(scale_x, scale_y);
    if (err) {
        return err;
    }
    err = output_gsave(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
    err = output_coordpair(scale_x, scale_y, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("TS\n", ps_ws);
#endif
}

/* The string finalisation routine. */
_kernel_oserror *font_stringend(CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
#if PSCoordSpeedUps
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_stringend\n", ps_ws);
    if (err) {
        return err;
    }
#endif
    (void)ps_job_ws;
    return NULL;
#else
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_stringend\n", ps_ws);
    if (err) {
        return err;
    }
#endif
    return output_grestore(ps_job_ws, ps_ws);
#endif
}

/* The pass initialisation routine. */
_kernel_oserror *font_passstart(uint32_t pass,
                               int32_t handle,
                               CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;
#if PSDebugFont
    err = output_immstring("% font_passstart\n", ps_ws);
    if (err) {
        return err;
    }
#endif

#if !PSTextSpeedUps
    if (pass == 1) {
        uint32_t *current = &ps_ws->globaltempws.fontPlotting.currentPSfont;
        *current = 0xFFFFFFFFu;
    }
#endif

    err = font_restorecolours(core_ws);
    if (err) {
        return err;
    }
    if (pass == 1) {
        return NULL;
    }

    uint32_t rgb = font_getbgrgb(core_job_ws, ps_job_ws);
    uint32_t *pending = &ps_ws->globaltempws.fontPlotting.pendingrubout_rgb;
    pending[0] = rgb;
    pending[1] = (uint32_t)core_ws->fontpaint_ruboutbox[0];
    return NULL;
}

/* The pass finalisation routine. */
_kernel_oserror *font_passend(uint32_t pass,
                             CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    if (pass != 2) {
        return NULL;
    }

#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_passend\n", ps_ws);
    if (err) {
        return err;
    }
#endif

    uint32_t *pending = &ps_ws->globaltempws.fontPlotting.pendingrubout_rgb;
    uint32_t rgb = pending[0];
    int32_t left = (int32_t)pending[1];
    int32_t right = core_ws->fontpaint_ruboutbox[2];

    return font_dorubout(core_ws, core_job_ws, ps_job_ws, ps_ws, rgb, left, right);
}

/* Printer specific code to handle the painting of a string chunk. */
_kernel_oserror *font_paintchunk(const uint8_t *chunk,
                                int32_t x,
                                int32_t y,
                                uint32_t length,
                                uint32_t pass,
                                CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;
#if PSDebugFont
    err = output_immstring("% font_paintchunk\n", ps_ws);
    if (err) {
        return err;
    }
#endif

    if (pass == 2) {
        uint32_t new_rgb = font_getbgrgb(core_job_ws, ps_job_ws);
        uint32_t *pending = &ps_ws->globaltempws.fontPlotting.pendingrubout_rgb;
        uint32_t pending_rgb = pending[0];
        int32_t pending_left = (int32_t)pending[1];

        if (new_rgb != pending_rgb) {
            err = font_dorubout(core_ws, core_job_ws,
                                ps_job_ws, ps_ws,
                                pending_rgb, pending_left, x);
            if (err) {
                return err;
            }
            pending[0] = new_rgb;
            pending[1] = (uint32_t)x;
        }
        return NULL;
    }

    FontHandle font_handle = core_ws->fontpaint_font;
    int font_changed = 0;

#if PSTextSpeedUps
    FontHandle *fontptr = ps_job_ws->currentfontptr;
    if (fontptr != NULL && *fontptr != font_handle) {
        *fontptr = font_handle;
        font_changed = 1;
    }
#else
    uint32_t *current = &ps_ws->globaltempws.fontPlotting.currentPSfont;
    if (*current != font_handle) {
        *current = font_handle;
        font_changed = 1;
    }
#endif

    if (font_changed) {
        int32_t size_x = 0;
        int32_t size_y = 0;
        err = XFont_ReadDefn(font_handle,
                             (char *)ps_ws->expansionbuffer,
                             0x4C4C5546u,
                             &size_x, &size_y);
        if (err) {
            return err;
        }

        const char *font_name = (const char *)ps_ws->expansionbuffer;
        const char *ps_font_name = NULL;

        const char *mapped = ps_job_ws->fontmapping[font_handle];
        if (mapped != 0) {
            ps_font_name = mapped;
#if PSDebugFont
            (void)output_immstring("% Font handle ", ps_ws);
            (void)output_numberspace((int32_t)font_handle, ps_ws);
            (void)output_immstring(" maps to ", ps_ws);
            (void)output_immstring(ps_font_name, ps_ws);
            (void)output_character('\n', ps_ws);
#endif
        } else if (ps_job_ws->jobverbose != 0) {
            const char *name_ptr = font_name;
            if (font_locatename(&name_ptr) != 0) {
                ps_font_name = defaultfont;
            } else {
                ps_font_name = name_ptr;
                char *mutable_name = (char *)ps_font_name;
                while (*mutable_name != '\0' && *mutable_name != '\\') {
                    mutable_name++;
                }
                *mutable_name = '\0';
            }
        } else {
            const char *match = NULL;
            uint8_t *enum_buf = (uint8_t *)ps_ws->globaltempws.fontPlotting.enumeration_buf;
            uint32_t handle_state = 0;
            uint32_t flags_state = 0;
            int first = 1;

            for (;;) {
                if (!first && handle_state == 0) {
                    break;
                }
                first = 0;

                uint32_t size = 12;
                _kernel_oserror *scan_err = XPDriver_MiscOp(2, enum_buf,
                                                           &size,
                                                           &handle_state,
                                                           &flags_state);
                if (scan_err) {
                    break;
                }
                if (size != 0) {
                    break;
                }

                uint32_t entry_flags = *(const uint32_t *)(enum_buf + 8);
                if (entry_flags != PDriverMiscOp_PS_Font) {
                    continue;
                }

                const char *local = (const char *)(uintptr_t)(*(const uint32_t *)(enum_buf + 0));
                if (font_comparenames(local, font_name) != 0) {
                    continue;
                }

                match = (const char *)(uintptr_t)(*(const uint32_t *)(enum_buf + 4));
                break;
            }

            ps_font_name = (match != NULL) ? match : defaultfont;

            ps_job_ws->fontmapping[font_handle] = ps_font_name;
#if PSDebugFont
            (void)output_immstring("% Mapping font handle ", ps_ws);
            (void)output_numberspace((int32_t)font_handle, ps_ws);
            (void)output_immstring(" to ", ps_ws);
            (void)output_immstring(ps_font_name, ps_ws);
            (void)output_character('\n', ps_ws);
#endif

            uint32_t r2 = (uint32_t)(uintptr_t)NullString;
            uint32_t r3 = PDriverMiscOp_PS_DF;
            uint32_t r4 = 0;
            (void)XPDriver_MiscOp(0, (void *)ps_font_name, &r2, &r3, &r4);
        }

        err = output_character('/', ps_ws);
        if (err) {
            return err;
        }
        const char *p = ps_font_name;
        while ((unsigned char)*p >= 32) {
            unsigned char ch = (unsigned char)*p++;
            if (ch == '*') {
                continue;
            }
            err = output_character(ch, ps_ws);
            if (err) {
                return err;
            }
        }
        err = output_character(' ', ps_ws);
        if (err) {
            return err;
        }
        err = output_coordpair(size_x, size_y, ps_ws);
        if (err) {
            return err;
        }
        err = output_immstring("Fn\n", ps_ws);
        if (err) {
            return err;
        }
    }

    uint32_t flags = core_ws->fontpaint_flags;

    if ((flags & fontpaintflag_reversed) != 0) {
        err = output_PSstringBackwards(chunk, length, ps_ws);
    } else {
        err = output_PSstring(chunk, length, ps_ws);
    }
    if (err) {
        return err;
    }

    uint32_t rgb = font_getfgrgb(core_job_ws, ps_job_ws);
    err = colour_setrealrgb(rgb, core_ws);
    if (err) {
        return err;
    }
#if PSCoordSpeedUps
    err = colour_ensure(core_ws);
    if (err) {
        return err;
    }
#endif

#if PSDebugFont
    err = output_immstring("\n% fontpaint_flags = ", ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace((int32_t)flags, ps_ws);
    if (err) {
        return err;
    }
    err = output_character('\n', ps_ws);
    if (err) {
        return err;
    }
#endif

    if ((flags & fontpaintflag_matrix) != 0) {
        err = output_immstring("GS ", ps_ws);
        if (err) {
            return err;
        }

        const int32_t *m = core_ws->fontpaint_matrix;
        err = output_coordpair(m[0], m[1], ps_ws);
        if (err) {
            return err;
        }
        err = output_coordpair(m[2], m[3], ps_ws);
        if (err) {
            return err;
        }
        int32_t tx = m[4] << 8;
        int32_t ty = m[5] << 8;
        err = output_coordpair(tx, ty, ps_ws);
        if (err) {
            return err;
        }

        int32_t start_x = x;
        int32_t start_y = y;
        if ((flags & fontpaintflag_reversed) != 0) {
            start_x = core_ws->fontpaint_paintendxy[0];
            start_y = core_ws->fontpaint_paintendxy[1];
        }
        err = output_coordpair(start_x, start_y, ps_ws);
        if (err) {
            return err;
        }

        err = output_immstring("T SDM\n", ps_ws);
        if (err) {
            return err;
        }
    }

    int32_t spaceaddX = core_ws->fontpaint_spaceaddX;
    int32_t spaceaddY = core_ws->fontpaint_spaceaddY;
    int32_t charaddX = core_ws->fontpaint_charaddX;
    int32_t charaddY = core_ws->fontpaint_charaddY;

    if ((spaceaddX | spaceaddY | charaddX | charaddY) != 0) {
        err = output_coordpair(spaceaddX, spaceaddY, ps_ws);
        if (err) {
            return err;
        }
#if PSAxisAlignedJustification
        if ((flags & fontpaintflag_matrix) != 0) {
            err = output_immstring("IT ", ps_ws);
            if (err) {
                return err;
            }
        }
#endif

        err = output_immstring("32 ", ps_ws);
        if (err) {
            return err;
        }

        err = output_coordpair(charaddX, charaddY, ps_ws);
        if (err) {
            return err;
        }
#if PSAxisAlignedJustification
        if ((flags & fontpaintflag_matrix) != 0) {
            err = output_immstring("IT ", ps_ws);
            if (err) {
                return err;
            }
        }
#endif

        int32_t scan_x = BigNum;
        int32_t scan_y = BigNum;
        err = XFont_ScanString(font_handle, chunk, 0x180u,
                               &scan_x, &scan_y, NULL, length, NULL);
        if (err) {
            return err;
        }
        err = output_coordpair(scan_x, scan_y, ps_ws);
        if (err) {
            return err;
        }

        int32_t ulpos = core_ws->fontpaint_ulpos;
        int32_t ulthick = core_ws->fontpaint_ulthick;
        if (ulthick != 0) {
            int32_t start_x = x;
            int32_t start_y = y;
            int32_t end_x = core_ws->fontpaint_paintendxy[0];
            int32_t end_y = core_ws->fontpaint_paintendxy[1];

            if ((flags & fontpaintflag_reversed) == 0) {
                end_x -= start_x;
                end_y -= start_y;
            } else {
                end_x = start_x - end_x;
                end_y = start_y - end_y;
            }

            int32_t ulpos_signed = (int32_t)((int8_t)ulpos);
            err = output_coordpair(end_x, end_y, ps_ws);
            if (err) {
                return err;
            }
#if PSAxisAlignedJustification
            if ((flags & fontpaintflag_matrix) != 0) {
                err = output_immstring("IT ", ps_ws);
                if (err) {
                    return err;
                }
            }
#endif

            err = output_coordpair(ulpos_signed, ulthick, ps_ws);
            if (err) {
                return err;
            }
        }

        int32_t start_x = 0;
        int32_t start_y = 0;
        if ((flags & fontpaintflag_matrix) == 0) {
            if ((flags & fontpaintflag_reversed) == 0) {
                start_x = x;
                start_y = y;
            } else {
                start_x = core_ws->fontpaint_paintendxy[0];
                start_y = core_ws->fontpaint_paintendxy[1];
            }
        }
        err = output_coordpair(start_x, start_y, ps_ws);
        if (err) {
            return err;
        }

        if (ulthick != 0) {
            err = output_immstring("U", ps_ws);
            if (err) {
                return err;
            }
        }

        err = output_immstring("J", ps_ws);
        if (err) {
            return err;
        }
    } else {
        int32_t scan_x = BigNum;
        int32_t scan_y = BigNum;
        err = XFont_ScanString(font_handle, chunk, 0x180u,
                               &scan_x, &scan_y, NULL, length, NULL);
        if (err) {
            return err;
        }
        err = output_coordpair(scan_x, scan_y, ps_ws);
        if (err) {
            return err;
        }

        int32_t start_x = 0;
        int32_t start_y = 0;
        if ((flags & fontpaintflag_matrix) == 0) {
            if ((flags & fontpaintflag_reversed) == 0) {
                start_x = x;
                start_y = y;
            } else {
                start_x = core_ws->fontpaint_paintendxy[0];
                start_y = core_ws->fontpaint_paintendxy[1];
            }
        }
        err = output_coordpair(start_x, start_y, ps_ws);
        if (err) {
            return err;
        }

        int32_t ulpos = core_ws->fontpaint_ulpos;
        int32_t ulthick = core_ws->fontpaint_ulthick;
        if (ulthick != 0) {
            int32_t ulpos_signed = (int32_t)((int8_t)ulpos);
            err = output_coordpair(ulpos_signed, ulthick, ps_ws);
            if (err) {
                return err;
            }

            if ((flags & fontpaintflag_kern) != 0) {
                int32_t kern_x = BigNum;
                int32_t kern_y = BigNum;
                err = XFont_ScanString(font_handle, chunk, 0x380u,
                                       &kern_x, &kern_y, NULL, length, NULL);
                if (err) {
                    return err;
                }
                err = output_coordpair(kern_x, kern_y, ps_ws);
                if (err) {
                    return err;
                }
            }

            err = output_immstring("U", ps_ws);
            if (err) {
                return err;
            }
        }
    }

    if ((flags & fontpaintflag_kern) != 0) {
        err = output_immstring("K", ps_ws);
        if (err) {
            return err;
        }
    }

    err = output_immstring("Tx\n", ps_ws);
    if (err) {
        return err;
    }

    if ((flags & fontpaintflag_matrix) != 0) {
        err = output_immstring("GR\n", ps_ws);
        if (err) {
            return err;
        }
    }

    return NULL;
}

/* The string colour setting routines. */
_kernel_oserror *font_bg(uint32_t gcol,
                        CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_bg\n", ps_ws);
    if (err) {
        return err;
    }
#else
    (void)ps_ws;
#endif

    ps_job_ws->absfontcols |= 1u;
    ps_job_ws->bgfontgcol = gcol;
    return NULL;
}

_kernel_oserror *font_fg(uint32_t gcol,
                        CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("%! font_fg\n", ps_ws);
    if (err) {
        return err;
    }
#else
    (void)ps_ws;
#endif

    ps_job_ws->absfontcols |= 2u;
    ps_job_ws->fgfontgcol = gcol;
    return NULL;
}

_kernel_oserror *font_absbg(uint32_t bbGGRR00,
                            CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_absbg\n", ps_ws);
    if (err) {
        return err;
    }
#else
    (void)ps_ws;
#endif

    ps_job_ws->absfontcols &= ~1u;
    ps_job_ws->bgfontrgb = bbGGRR00;
    return NULL;
}

_kernel_oserror *font_absfg(uint32_t bbGGRR00,
                            CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_absfg\n", ps_ws);
    if (err) {
        return err;
    }
#else
    (void)ps_ws;
#endif

    ps_job_ws->absfontcols &= ~2u;
    ps_job_ws->fgfontrgb = bbGGRR00;
    return NULL;
}

_kernel_oserror *font_coloffset(int32_t offset,
                                CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_coloffset\n", ps_ws);
    if (err) {
        return err;
    }
#else
    (void)ps_ws;
#endif

    ps_job_ws->fgfontoff = (uint32_t)offset;
    return NULL;
}

_kernel_oserror *font_savecolours(CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_savecolours\n", ps_ws);
    if (err) {
        return err;
    }
#else
    (void)ps_ws;
#endif

    ps_job_ws->absfontcols2 = ps_job_ws->absfontcols;
    ps_job_ws->bgfontrgb2 = ps_job_ws->bgfontrgb;
    ps_job_ws->fgfontrgb2 = ps_job_ws->fgfontrgb;
    ps_job_ws->bgfontgcol2 = ps_job_ws->bgfontgcol;
    ps_job_ws->fgfontgcol2 = ps_job_ws->fgfontgcol;
    ps_job_ws->fgfontoff2 = ps_job_ws->fgfontoff;
    return NULL;
}

_kernel_oserror *font_restorecolours(CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    (void)ps_ws;

    ps_job_ws->absfontcols = ps_job_ws->absfontcols2;
    ps_job_ws->bgfontrgb = ps_job_ws->bgfontrgb2;
    ps_job_ws->fgfontrgb = ps_job_ws->fgfontrgb2;
    ps_job_ws->bgfontgcol = ps_job_ws->bgfontgcol2;
    ps_job_ws->fgfontgcol = ps_job_ws->fgfontgcol2;
    ps_job_ws->fgfontoff = ps_job_ws->fgfontoff2;
    return NULL;
}
