#include "Core/PDriver.h"
#include "Font.h"

#include "Colour.h"
#include "PDriverPS.h"
#define PDRIVERPS_PRIVATE_NO_COMPAT_MACROS
#include "Private.h"

#include "Core/Colour.h"
#include "Core/Constants.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <stddef.h>
#include <stdint.h>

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
    if (lhs == nullptr && rhs == nullptr) {
        return 0;
    }
    if (lhs == nullptr || rhs == nullptr) {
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
        enc_a = nullptr;
    }
    const char *enc_b = b;
    if (font_locateescape(&enc_b, 'E') != 0) {
        enc_b = nullptr;
    }
    if (font_compareR4andR5(enc_a, enc_b) != 0) {
        return -1;
    }

    const char *mat_a = a;
    if (font_locateescape(&mat_a, 'M') != 0) {
        mat_a = nullptr;
    }
    const char *mat_b = b;
    if (font_locateescape(&mat_b, 'M') != 0) {
        mat_b = nullptr;
    }
    if (font_compareR4andR5(mat_a, mat_b) != 0) {
        return -1;
    }

    return 0;
}

/* Routines to get the correct RGB value for the foreground/background font colours. */
static uint32_t font_getfgrgb(const JobWS& jobWS)
{
    uint32_t abs = jobWS.absfontcols;
    if ((abs & 2u) == 0u) {
        return jobWS.fgfontrgb;
    }

    uint32_t gcol = jobWS.fgfontgcol + jobWS.fgfontoff;
    return gcol_lookup(gcol << 8, jobWS);
}

static uint32_t font_getbgrgb(const JobWS& jobWS)
{
    uint32_t abs = jobWS.absfontcols;
    if ((abs & 1u) == 0u) {
        return jobWS.bgfontrgb;
    }

    uint32_t gcol = jobWS.bgfontgcol;
    return gcol_lookup(gcol << 8, jobWS);
}

/* Subroutine to print a chunk of rubout box. */
static _kernel_oserror *font_dorubout(CoreWS& ws,
                                    JobWS& jobWS,
                                    PDriverWS& psWS,
                                    uint32_t bbGGRR00,
                                    int32_t left,
                                    int32_t right) {
    (void)jobWS;
    int32_t box_left = ws.fontpaint_ruboutbox[0];
    int32_t box_bottom = ws.fontpaint_ruboutbox[1];
    int32_t box_right = ws.fontpaint_ruboutbox[2];
    int32_t box_top = ws.fontpaint_ruboutbox[3];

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
        return nullptr;
    }

    _kernel_oserror *err = colour_setrealrgb(bbGGRR00, ws);
    if (err) {
        return err;
    }
#if PSCoordSpeedUps
    err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif

    err = output_coordpair(left, box_bottom, psWS);
    if (err) {
        return err;
    }
    err = output_coordpair(right, box_top, psWS);
    if (err) {
        return err;
    }
    return output_immstring("Bx fill\n", psWS);
}

static void invalidate_fontstack(FontHandle font,
                                 JobWS& jobWS,
                                 PDriverWS& psWS) {
#if PSTextSpeedUps
    uint32_t *base = jobWS.currentfonts;
    uint32_t *end = jobWS.currentfontptr;
    if (end < base) {
        return;
    }

    for (uint32_t *ptr = base; ptr <= end; ++ptr) {
        if (*ptr == font) {
            *ptr = 0xFFFFFFFFu;
        }
    }
#else
    FontHandle *current = (FontHandle *)&psWS.globaltempws.fontPlotting.currentPSfont;
    if (*current == font) {
        *current = 0xFFFFFFFFu;
    }
#endif
}

/* Printer specific code for SWI PDriver_DeclareFont. */
_kernel_oserror *font_declare(const char *name,
                             uint32_t flags,
                             int32_t handle,
                             CoreWS& ws) {
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
    (void)handle;

#if BeingDeveloped
    int32_t len = -1;
    _kernel_oserror *dev_err = OS::xreadVarVal(forcekerns_name, nullptr, &len, 0);
    if (!dev_err && len != 0) {
        flags |= 2u;
    }
#endif

    if (name == nullptr) {
        if (jobWS.declaredfonts.head() == nullptr) {
            jobWS.declaredfonts.init();
        }
#if PSDebugFont
        _kernel_oserror *err = output_immstring("% End of declared fonts\n", psWS);
        if (err) {
            return err;
        }
#endif
        return nullptr;
    }

    size_t count = 0;
    while ((unsigned char)name[count] > ' ') {
        count++;
    }
    count++;

    size_t size = count + 8;
    void* block;
    _kernel_oserror *err = rma_claim(size, block);
    if (err) {
        return err;
    }

#if PSDebugFont
    err = output_immstring("% Declare font '", psWS);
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
        err = output_character((uint8_t)ch, psWS);
        if (err) {
            return err;
        }
#endif
        idx++;
    }

#if PSDebugFont
    err = output_immstring("'\n", psWS);
    if (err) {
        return err;
    }
#endif

    DeclaredFont *node = (DeclaredFont *)block;
    jobWS.declaredfonts.addHead(node);
    return nullptr;
}

/* Invalidate any references to the font handle in the font stack. */
_kernel_oserror *font_losefont(FontHandle handle,
                              CoreWS& ws) {
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
    if (handle == 0) {
        font_fontslost(ws);
        return nullptr;
    }

    invalidate_fontstack(handle, jobWS, psWS);
    jobWS.fontmapping[handle] = 0;
    return nullptr;
}

void font_fontslost(CoreWS& ws) {
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
    for (int32_t idx = 255; idx >= 0; --idx) {
        invalidate_fontstack((uint32_t)idx, jobWS, psWS);
        jobWS.fontmapping[idx] = 0;
    }
}

/* The string initialisation routine. */
_kernel_oserror *font_stringstart(FontHandle handle,
                                 CoreWS& ws,
                                 uint32_t *max_chars_minus1,
                                 uint32_t *passes) {
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
    _kernel_oserror *err = nullptr;
#if PSDebugFont
    err = output_immstring("% font_stringstart\n", psWS);
    if (err) {
        return err;
    }
#endif

    if (max_chars_minus1) {
        *max_chars_minus1 = 0xFF00u;
    }

#if PSCoordSpeedUps
    uint32_t passcount = ws.fontpaint_initflags & fontpaintflag_rubout;
    if (passcount == 0) {
        passcount = 1;
    }
    if (passes) {
        *passes = passcount;
    }

    return ensure_textcoords(jobWS, psWS);
#else
    uint32_t passcount = ws.fontpaint_flags & fontpaintflag_rubout;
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
    err = output_gsave(jobWS, psWS);
    if (err) {
        return err;
    }
    err = output_coordpair(scale_x, scale_y, psWS);
    if (err) {
        return err;
    }
    return output_immstring("TS\n", psWS);
#endif
}

/* The string finalisation routine. */
_kernel_oserror *font_stringend(CoreWS& ws) {
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
#if PSCoordSpeedUps
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_stringend\n", psWS);
    if (err) {
        return err;
    }
#endif
    (void)jobWS;
    return nullptr;
#else
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_stringend\n", psWS);
    if (err) {
        return err;
    }
#endif
    return output_grestore(jobWS, psWS);
#endif
}

/* The pass initialisation routine. */
_kernel_oserror *font_passstart(uint32_t pass,
                               int32_t handle,
                               CoreWS& ws) {
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
    _kernel_oserror *err = nullptr;
#if PSDebugFont
    err = output_immstring("% font_passstart\n", psWS);
    if (err) {
        return err;
    }
#endif

#if !PSTextSpeedUps
    if (pass == 1) {
        uint32_t *current = &psWS.globaltempws.fontPlotting.currentPSfont;
        *current = 0xFFFFFFFFu;
    }
#endif

    err = font_restorecolours(ws);
    if (err) {
        return err;
    }
    if (pass == 1) {
        return nullptr;
    }

    uint32_t rgb = font_getbgrgb(jobWS);
    uint32_t *pending = &psWS.globaltempws.fontPlotting.pendingrubout_rgb;
    pending[0] = rgb;
    pending[1] = (uint32_t)ws.fontpaint_ruboutbox[0];
    return nullptr;
}

/* The pass finalisation routine. */
_kernel_oserror *font_passend(uint32_t pass,
                             CoreWS& ws) {
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
    if (pass != 2) {
        return nullptr;
    }

#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_passend\n", psWS);
    if (err) {
        return err;
    }
#endif

    uint32_t *pending = &psWS.globaltempws.fontPlotting.pendingrubout_rgb;
    uint32_t rgb = pending[0];
    int32_t left = (int32_t)pending[1];
    int32_t right = ws.fontpaint_ruboutbox[2];

    return font_dorubout(ws, jobWS, psWS, rgb, left, right);
}

/* Printer specific code to handle the painting of a string chunk. */
_kernel_oserror *font_paintchunk(const uint8_t *chunk,
                                int32_t x,
                                int32_t y,
                                uint32_t length,
                                uint32_t pass,
                                CoreWS& ws) {
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
    _kernel_oserror *err = nullptr;
#if PSDebugFont
    err = output_immstring("% font_paintchunk\n", psWS);
    if (err) {
        return err;
    }
#endif

    if (pass == 2) {
        uint32_t new_rgb = font_getbgrgb(jobWS);
        uint32_t *pending = &psWS.globaltempws.fontPlotting.pendingrubout_rgb;
        uint32_t pending_rgb = pending[0];
        int32_t pending_left = (int32_t)pending[1];

        if (new_rgb != pending_rgb) {
            err = font_dorubout(ws, jobWS,
                                psWS,
                                pending_rgb, pending_left, x);
            if (err) {
                return err;
            }
            pending[0] = new_rgb;
            pending[1] = (uint32_t)x;
        }
        return nullptr;
    }

    FontHandle font_handle = ws.fontpaint_font;
    int font_changed = 0;

#if PSTextSpeedUps
    FontHandle *fontptr = jobWS.currentfontptr;
    if (fontptr != nullptr && *fontptr != font_handle) {
        *fontptr = font_handle;
        font_changed = 1;
    }
#else
    uint32_t *current = &psWS.globaltempws.fontPlotting.currentPSfont;
    if (*current != font_handle) {
        *current = font_handle;
        font_changed = 1;
    }
#endif

    if (font_changed) {
        int32_t size_x = 0;
        int32_t size_y = 0;
        err = XFont_ReadDefn(font_handle,
                             (char *)psWS.expansionbuffer,
                             0x4C4C5546u,
                             &size_x, &size_y);
        if (err) {
            return err;
        }

        const char *font_name = (const char *)psWS.expansionbuffer;
        const char *ps_font_name = nullptr;

        const char *mapped = jobWS.fontmapping[font_handle];
        if (mapped != 0) {
            ps_font_name = mapped;
#if PSDebugFont
            (void)output_immstring("% Font handle ", psWS);
            (void)output_numberspace((int32_t)font_handle, psWS);
            (void)output_immstring(" maps to ", psWS);
            (void)output_immstring(ps_font_name, psWS);
            (void)output_character('\n', psWS);
#endif
        } else if (jobWS.jobverbose != 0) {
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
            const char *match = nullptr;
            uint8_t *enum_buf = (uint8_t *)psWS.globaltempws.fontPlotting.enumeration_buf;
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

            ps_font_name = (match != nullptr) ? match : defaultfont;

            jobWS.fontmapping[font_handle] = ps_font_name;
#if PSDebugFont
            (void)output_immstring("% Mapping font handle ", psWS);
            (void)output_numberspace((int32_t)font_handle, psWS);
            (void)output_immstring(" to ", psWS);
            (void)output_immstring(ps_font_name, psWS);
            (void)output_character('\n', psWS);
#endif

            uint32_t r2 = (uint32_t)(uintptr_t)NullString;
            uint32_t r3 = PDriverMiscOp_PS_DF;
            uint32_t r4 = 0;
            (void)XPDriver_MiscOp(0, (void *)ps_font_name, &r2, &r3, &r4);
        }

        err = output_character('/', psWS);
        if (err) {
            return err;
        }
        const char *p = ps_font_name;
        while ((unsigned char)*p >= 32) {
            unsigned char ch = (unsigned char)*p++;
            if (ch == '*') {
                continue;
            }
            err = output_character(ch, psWS);
            if (err) {
                return err;
            }
        }
        err = output_character(' ', psWS);
        if (err) {
            return err;
        }
        err = output_coordpair(size_x, size_y, psWS);
        if (err) {
            return err;
        }
        err = output_immstring("Fn\n", psWS);
        if (err) {
            return err;
        }
    }

    uint32_t flags = ws.fontpaint_flags;

    if ((flags & fontpaintflag_reversed) != 0) {
        err = output_PSstringBackwards(chunk, length, psWS);
    } else {
        err = output_PSstring(chunk, length, psWS);
    }
    if (err) {
        return err;
    }

    uint32_t rgb = font_getfgrgb(jobWS);
    err = colour_setrealrgb(rgb, ws);
    if (err) {
        return err;
    }
#if PSCoordSpeedUps
    err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif

#if PSDebugFont
    err = output_immstring("\n% fontpaint_flags = ", psWS);
    if (err) {
        return err;
    }
    err = output_numberspace((int32_t)flags, psWS);
    if (err) {
        return err;
    }
    err = output_character('\n', psWS);
    if (err) {
        return err;
    }
#endif

    if ((flags & fontpaintflag_matrix) != 0) {
        err = output_immstring("GS ", psWS);
        if (err) {
            return err;
        }

        const int32_t *m = ws.fontpaint_matrix;
        err = output_coordpair(m[0], m[1], psWS);
        if (err) {
            return err;
        }
        err = output_coordpair(m[2], m[3], psWS);
        if (err) {
            return err;
        }
        int32_t tx = m[4] << 8;
        int32_t ty = m[5] << 8;
        err = output_coordpair(tx, ty, psWS);
        if (err) {
            return err;
        }

        int32_t start_x = x;
        int32_t start_y = y;
        if ((flags & fontpaintflag_reversed) != 0) {
            start_x = ws.fontpaint_paintendxy[0];
            start_y = ws.fontpaint_paintendxy[1];
        }
        err = output_coordpair(start_x, start_y, psWS);
        if (err) {
            return err;
        }

        err = output_immstring("T SDM\n", psWS);
        if (err) {
            return err;
        }
    }

    int32_t spaceaddX = ws.fontpaint_spaceaddX;
    int32_t spaceaddY = ws.fontpaint_spaceaddY;
    int32_t charaddX = ws.fontpaint_charaddX;
    int32_t charaddY = ws.fontpaint_charaddY;

    if ((spaceaddX | spaceaddY | charaddX | charaddY) != 0) {
        err = output_coordpair(spaceaddX, spaceaddY, psWS);
        if (err) {
            return err;
        }
#if PSAxisAlignedJustification
        if ((flags & fontpaintflag_matrix) != 0) {
            err = output_immstring("IT ", psWS);
            if (err) {
                return err;
            }
        }
#endif

        err = output_immstring("32 ", psWS);
        if (err) {
            return err;
        }

        err = output_coordpair(charaddX, charaddY, psWS);
        if (err) {
            return err;
        }
#if PSAxisAlignedJustification
        if ((flags & fontpaintflag_matrix) != 0) {
            err = output_immstring("IT ", psWS);
            if (err) {
                return err;
            }
        }
#endif

        int32_t scan_x = BigNum;
        int32_t scan_y = BigNum;
        err = XFont_ScanString(font_handle, chunk, 0x180u,
                               &scan_x, &scan_y, nullptr, length, nullptr);
        if (err) {
            return err;
        }
        err = output_coordpair(scan_x, scan_y, psWS);
        if (err) {
            return err;
        }

        int32_t ulpos = ws.fontpaint_ulpos;
        int32_t ulthick = ws.fontpaint_ulthick;
        if (ulthick != 0) {
            int32_t start_x = x;
            int32_t start_y = y;
            int32_t end_x = ws.fontpaint_paintendxy[0];
            int32_t end_y = ws.fontpaint_paintendxy[1];

            if ((flags & fontpaintflag_reversed) == 0) {
                end_x -= start_x;
                end_y -= start_y;
            } else {
                end_x = start_x - end_x;
                end_y = start_y - end_y;
            }

            int32_t ulpos_signed = (int32_t)((int8_t)ulpos);
            err = output_coordpair(end_x, end_y, psWS);
            if (err) {
                return err;
            }
#if PSAxisAlignedJustification
            if ((flags & fontpaintflag_matrix) != 0) {
                err = output_immstring("IT ", psWS);
                if (err) {
                    return err;
                }
            }
#endif

            err = output_coordpair(ulpos_signed, ulthick, psWS);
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
                start_x = ws.fontpaint_paintendxy[0];
                start_y = ws.fontpaint_paintendxy[1];
            }
        }
        err = output_coordpair(start_x, start_y, psWS);
        if (err) {
            return err;
        }

        if (ulthick != 0) {
            err = output_immstring("U", psWS);
            if (err) {
                return err;
            }
        }

        err = output_immstring("J", psWS);
        if (err) {
            return err;
        }
    } else {
        int32_t scan_x = BigNum;
        int32_t scan_y = BigNum;
        err = XFont_ScanString(font_handle, chunk, 0x180u,
                               &scan_x, &scan_y, nullptr, length, nullptr);
        if (err) {
            return err;
        }
        err = output_coordpair(scan_x, scan_y, psWS);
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
                start_x = ws.fontpaint_paintendxy[0];
                start_y = ws.fontpaint_paintendxy[1];
            }
        }
        err = output_coordpair(start_x, start_y, psWS);
        if (err) {
            return err;
        }

        int32_t ulpos = ws.fontpaint_ulpos;
        int32_t ulthick = ws.fontpaint_ulthick;
        if (ulthick != 0) {
            int32_t ulpos_signed = (int32_t)((int8_t)ulpos);
            err = output_coordpair(ulpos_signed, ulthick, psWS);
            if (err) {
                return err;
            }

            if ((flags & fontpaintflag_kern) != 0) {
                int32_t kern_x = BigNum;
                int32_t kern_y = BigNum;
                err = XFont_ScanString(font_handle, chunk, 0x380u,
                                       &kern_x, &kern_y, nullptr, length, nullptr);
                if (err) {
                    return err;
                }
                err = output_coordpair(kern_x, kern_y, psWS);
                if (err) {
                    return err;
                }
            }

            err = output_immstring("U", psWS);
            if (err) {
                return err;
            }
        }
    }

    if ((flags & fontpaintflag_kern) != 0) {
        err = output_immstring("K", psWS);
        if (err) {
            return err;
        }
    }

    err = output_immstring("Tx\n", psWS);
    if (err) {
        return err;
    }

    if ((flags & fontpaintflag_matrix) != 0) {
        err = output_immstring("GR\n", psWS);
        if (err) {
            return err;
        }
    }

    return nullptr;
}

/* The string colour setting routines. */
_kernel_oserror *font_bg(uint32_t gcol,
                        CoreWS& ws) {
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_bg\n", psWS);
    if (err) {
        return err;
    }
#else
    (void)psWS;
#endif

    jobWS.absfontcols |= 1u;
    jobWS.bgfontgcol = gcol;
    return nullptr;
}

_kernel_oserror *font_fg(uint32_t gcol,
                        CoreWS& ws) {
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("%! font_fg\n", psWS);
    if (err) {
        return err;
    }
#else
    (void)psWS;
#endif

    jobWS.absfontcols |= 2u;
    jobWS.fgfontgcol = gcol;
    return nullptr;
}

_kernel_oserror *font_absbg(uint32_t bbGGRR00,
                            CoreWS& ws) {
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_absbg\n", psWS);
    if (err) {
        return err;
    }
#else
    (void)psWS;
#endif

    jobWS.absfontcols &= ~1u;
    jobWS.bgfontrgb = bbGGRR00;
    return nullptr;
}

_kernel_oserror *font_absfg(uint32_t bbGGRR00,
                            CoreWS& ws) {
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_absfg\n", psWS);
    if (err) {
        return err;
    }
#else
    (void)psWS;
#endif

    jobWS.absfontcols &= ~2u;
    jobWS.fgfontrgb = bbGGRR00;
    return nullptr;
}

_kernel_oserror *font_coloffset(int32_t offset,
                                CoreWS& ws) {
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_coloffset\n", psWS);
    if (err) {
        return err;
    }
#else
    (void)psWS;
#endif

    jobWS.fgfontoff = (uint32_t)offset;
    return nullptr;
}

_kernel_oserror *font_savecolours(CoreWS& ws) {
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_savecolours\n", psWS);
    if (err) {
        return err;
    }
#else
    (void)psWS;
#endif

    jobWS.absfontcols2 = jobWS.absfontcols;
    jobWS.bgfontrgb2 = jobWS.bgfontrgb;
    jobWS.fgfontrgb2 = jobWS.fgfontrgb;
    jobWS.bgfontgcol2 = jobWS.bgfontgcol;
    jobWS.fgfontgcol2 = jobWS.fgfontgcol;
    jobWS.fgfontoff2 = jobWS.fgfontoff;
    return nullptr;
}

_kernel_oserror *font_restorecolours(CoreWS& ws) {
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
    (void)psWS;

    jobWS.absfontcols = jobWS.absfontcols2;
    jobWS.bgfontrgb = jobWS.bgfontrgb2;
    jobWS.fgfontrgb = jobWS.fgfontrgb2;
    jobWS.bgfontgcol = jobWS.bgfontgcol2;
    jobWS.fgfontgcol = jobWS.fgfontgcol2;
    jobWS.fgfontoff = jobWS.fgfontoff2;
    return nullptr;
}
