#include "PDriverPDF/Font.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "Core/Colour.h"
#include "Core/Constants.h"
#include "Core/OS.h"
#include "PDriverPDF/Colour.h"
#include "PDriverPDF/PDriverPDF.h"
#define PDRIVERPDF_PRIVATE_NO_COMPAT_MACROS
#include "PDriverPDF/Private.h"

/* Keep legacy PS logic excluded while PDF-native text path is enabled. */
#define PDF_FONT_STUB 1

extern const uint32_t ModHandReason_Claim;
extern const uint32_t ModHandReason_Free;
extern const uint32_t PDriverMiscOp_PS_Font;
extern const uint32_t PDriverMiscOp_PS_DF;

/* Transitional overloads while migrating backend entry points to workspace-last. */
_kernel_oserror *font_restorecolours(int32_t handle, CoreGlobalWorkspace *core_ws);


static const char defaultfont[] = "Courier";
static const char NullString[] = "XXXX";

#if BeingDeveloped
static const char forcekerns_name[] = "PDriver$PSForceKerning";
#endif

static int font_name_ieq(const char *a, const char *b) {
    if (a == NULL || b == NULL) {
        return 0;
    }
    while (*a != '\0' && *b != '\0') {
        uint8_t ca = (uint8_t)*a++;
        uint8_t cb = (uint8_t)*b++;
        if (ca >= 'A' && ca <= 'Z') {
            ca = (uint8_t)(ca + ('a' - 'A'));
        }
        if (cb >= 'A' && cb <= 'Z') {
            cb = (uint8_t)(cb + ('a' - 'A'));
        }
        if (ca != cb) {
            return 0;
        }
    }
    return (*a == '\0' && *b == '\0');
}

static int font_is_symbolic(const char *name) {
    return font_name_ieq(name, "Symbol") ||
           font_name_ieq(name, "ZapfDingbats");
}

static _kernel_oserror *font_output_realspace(int32_t numerator,
                                             int32_t denominator,
                                            PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_real(numerator, denominator, ps_ws);
    if (err) {
        return err;
    }
    return output_character(' ', ps_ws);
}

static _kernel_oserror *font_output_text_matrix(const int32_t *matrix,
                                               int32_t tx,
                                               int32_t ty,
                                            PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = font_output_realspace(matrix[0], 65536, ps_ws);
    if (err) {
        return err;
    }
    err = font_output_realspace(matrix[1], 65536, ps_ws);
    if (err) {
        return err;
    }
    err = font_output_realspace(matrix[2], 65536, ps_ws);
    if (err) {
        return err;
    }
    err = font_output_realspace(matrix[3], 65536, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(tx, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(ty, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("Tm\n", ps_ws);
}

static const char *font_trim_name(const char *name, char *buffer, size_t size) {
    if (name == NULL || size == 0) {
        return defaultfont;
    }

    size_t out = 0;
    if (*name == '/') {
        name++;
    }
    while ((unsigned char)*name >= 32 && *name != '\\' && out + 1 < size) {
        char ch = *name++;
        if (ch == '*') {
            continue;
        }
        buffer[out++] = ch;
    }
    buffer[out] = '\0';
    if (out == 0) {
        return defaultfont;
    }
    return buffer;
}

static int font_name_contains_ieq(const char *haystack, const char *needle) {
    if (haystack == NULL || needle == NULL || *needle == '\0') {
        return 0;
    }

    for (const char *h = haystack; *h != '\0'; ++h) {
        const char *p = h;
        const char *q = needle;
        while (*p != '\0' && *q != '\0') {
            uint8_t cp = (uint8_t)*p++;
            uint8_t cq = (uint8_t)*q++;
            if (cp >= 'A' && cp <= 'Z') {
                cp = (uint8_t)(cp + ('a' - 'A'));
            }
            if (cq >= 'A' && cq <= 'Z') {
                cq = (uint8_t)(cq + ('a' - 'A'));
            }
            if (cp != cq) {
                break;
            }
        }
        if (*q == '\0') {
            return 1;
        }
    }
    return 0;
}

static int font_name_starts_ieq(const char *name, const char *prefix) {
    if (name == NULL || prefix == NULL) {
        return 0;
    }
    while (*prefix != '\0') {
        uint8_t cn = (uint8_t)*name++;
        uint8_t cp = (uint8_t)*prefix++;
        if (cn >= 'A' && cn <= 'Z') {
            cn = (uint8_t)(cn + ('a' - 'A'));
        }
        if (cp >= 'A' && cp <= 'Z') {
            cp = (uint8_t)(cp + ('a' - 'A'));
        }
        if (cn != cp) {
            return 0;
        }
    }
    return 1;
}

static const char *font_map_to_pdf_base14(const char *name,
                                          uint32_t *symbolic_out) {
    /* Fallback when we don't have an embedded Type1 for this font. */
    int bold = font_name_contains_ieq(name, "bold") ||
               font_name_contains_ieq(name, "demi");
    int italic = font_name_contains_ieq(name, "italic") ||
                 font_name_contains_ieq(name, "oblique") ||
                 font_name_contains_ieq(name, "slanted");

    if (font_name_starts_ieq(name, "Trinity") ||
        font_name_starts_ieq(name, "Times")) {
        if (bold && italic) {
            return "Times-BoldItalic";
        }
        if (bold) {
            return "Times-Bold";
        }
        if (italic) {
            return "Times-Italic";
        }
        return "Times-Roman";
    }

    if (font_name_starts_ieq(name, "Homerton") ||
        font_name_starts_ieq(name, "Helvetica")) {
        if (bold && italic) {
            return "Helvetica-BoldOblique";
        }
        if (bold) {
            return "Helvetica-Bold";
        }
        if (italic) {
            return "Helvetica-Oblique";
        }
        return "Helvetica";
    }

    if (font_name_starts_ieq(name, "Corpus") ||
        font_name_starts_ieq(name, "Courier")) {
        if (bold && italic) {
            return "Courier-BoldOblique";
        }
        if (bold) {
            return "Courier-Bold";
        }
        if (italic) {
            return "Courier-Oblique";
        }
        return "Courier";
    }

    if (font_name_starts_ieq(name, "Selwyn") ||
        font_name_starts_ieq(name, "ZapfDingbats")) {
        if (symbolic_out) {
            *symbolic_out = 1u;
        }
        return "ZapfDingbats";
    }

    if (font_name_starts_ieq(name, "Sidney") ||
        font_name_starts_ieq(name, "Symbol")) {
        if (symbolic_out) {
            *symbolic_out = 1u;
        }
        return "Symbol";
    }

    return name;
}

static const char *font_makepsfont_resolve_name(const char *name,
                                                uint32_t paint_flags,
                                                char *buffer,
                                                uint32_t buffer_size) {
    if (name == NULL || buffer == NULL || buffer_size == 0u) {
        return name;
    }

    memset(buffer, 0, buffer_size);

    uint32_t flags = 0u;
    /* Use transient naming path (RO_/RK_) and RF/RFE remap semantics. */
    flags |= (1u << 2) | (1u << 4);
    if ((paint_flags & fontpaintflag_kern) != 0u) {
        flags |= (1u << 3);
    }

    _kernel_oserror *err = XMakePSFont_MakeFont(-2, name,
                                               (uint32_t)(uintptr_t)buffer,
                                               buffer_size,
                                               flags);
    if (err != NULL || buffer[0] == '\0') {
        return name;
    }
    return buffer;
}

static _kernel_oserror *font_output_identity_text_matrix(int32_t tx,
                                                        int32_t ty,
                                                    PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_immstring("1 0 0 1 ", ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(tx, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(ty, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("Tm\n", ps_ws);
}

static _kernel_oserror *font_output_pdf_charliteral(uint8_t ch,
                                                   PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_character('(', ps_ws);
    if (err) {
        return err;
    }

    if (ch < ' ' || ch >= 126) {
        err = output_character('\\', ps_ws);
        if (err) {
            return err;
        }
        err = output_character((uint8_t)('0' + (ch >> 6)), ps_ws);
        if (err) {
            return err;
        }
        err = output_character((uint8_t)('0' + ((ch >> 3) & 0x7)), ps_ws);
        if (err) {
            return err;
        }
        err = output_character((uint8_t)('0' + (ch & 0x7)), ps_ws);
        if (err) {
            return err;
        }
    } else {
        if (ch == '\\' || ch == '(' || ch == ')') {
            err = output_character('\\', ps_ws);
            if (err) {
                return err;
            }
        }
        err = output_character(ch, ps_ws);
        if (err) {
            return err;
        }
    }

    return output_character(')', ps_ws);
}

static uint32_t font_codeunit_bytes(uint32_t flags) {
#if UCSText
    uint32_t width = flags & (fontpaintflag_16bit | fontpaintflag_32bit);
    if (width == fontpaintflag_32bit) {
        return 4u;
    }
    if (width == fontpaintflag_16bit) {
        return 2u;
    }
#else
    (void)flags;
#endif
    return 1u;
}

static _kernel_oserror *font_output_glyph_tj(const uint8_t *glyph,
                                            uint32_t glyph_len,
                                        PDriverPDFGlobalWorkspace *ps_ws) {
    if (glyph_len == 1u) {
        _kernel_oserror *err = font_output_pdf_charliteral(glyph[0], ps_ws);
        if (err) {
            return err;
        }
        return output_immstring(" Tj\n", ps_ws);
    }

    _kernel_oserror *err = output_PSstring(glyph, glyph_len, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("Tj\n", ps_ws);
}

static _kernel_oserror *font_make_reversed_units(const uint8_t *chunk,
                                                uint32_t length,
                                                uint32_t unit_bytes,
                                                uint8_t **reversed_out) {
    *reversed_out = NULL;
    if (chunk == NULL || length == 0u) {
        return NULL;
    }

    void *block = NULL;
    _kernel_oserror *err = XOS_Module(ModHandReason_Claim, NULL, length, &block);
    if (err) {
        return err;
    }

    uint8_t *dst = (uint8_t *)block;
    uint32_t units = length / unit_bytes;
    for (uint32_t i = 0; i < units; ++i) {
        const uint8_t *src = chunk + ((units - 1u - i) * unit_bytes);
        memcpy(dst + (i * unit_bytes), src, unit_bytes);
    }

    *reversed_out = dst;
    return NULL;
}

static _kernel_oserror *font_scanstring_prefix(uint32_t font_handle,
                                              const uint8_t *text,
                                              uint32_t length,
                                              uint32_t flags,
                                              int32_t spaceaddX,
                                              int32_t spaceaddY,
                                              int32_t charaddX,
                                              int32_t charaddY,
                                              int32_t *x_out,
                                              int32_t *y_out) {
    uint32_t scan_flags = flags;
#if UCSText
    scan_flags &= (fontpaintflag_kern | fontpaintflag_matrix |
                   fontpaintflag_16bit | fontpaintflag_32bit);
#else
    scan_flags &= (fontpaintflag_kern | fontpaintflag_matrix);
#endif
    scan_flags &= ~fontpaintflag_reversed;
    scan_flags |= (fontpaintflag_coordsblk | fontpaintflag_usehandle | fontpaintflag_length);

    int32_t coord_block[5];
    coord_block[0] = spaceaddX;
    coord_block[1] = spaceaddY;
    coord_block[2] = charaddX;
    coord_block[3] = charaddY;
    coord_block[4] = -1;

    int32_t scan_x = BigNum;
    int32_t scan_y = BigNum;
    _kernel_oserror *err = XFont_ScanString((int32_t)font_handle, text, scan_flags,
                                           &scan_x, &scan_y, coord_block,
                                           length, NULL);
    if (err) {
        return err;
    }

    *x_out = scan_x;
    *y_out = scan_y;
    return NULL;
}

static _kernel_oserror *font_draw_underline(uint32_t flags,
                                           int32_t start_x,
                                           int32_t start_y,
                                           int32_t end_x,
                                           int32_t end_y,
                                           int32_t ulpos_signed,
                                           int32_t ulthick,
                                        CoreGlobalWorkspace *core_ws,
                                           PDriverPDFJobWorkspace *ps_job_ws,
                                           PDriverPDFGlobalWorkspace *ps_ws) {
    if (ulthick == 0) {
        return NULL;
    }

    int32_t sx = start_x;
    int32_t sy = start_y;
    int32_t ex = end_x;
    int32_t ey = end_y;

    if ((flags & fontpaintflag_matrix) != 0u) {
        const int32_t *m = core_ws->fontpaint_matrix;
        int32_t offx = (int32_t)(((int64_t)m[2] * ulpos_signed) >> 16);
        int32_t offy = (int32_t)(((int64_t)m[3] * ulpos_signed) >> 16);
        sx += offx;
        sy += offy;
        ex += offx;
        ey += offy;
    } else {
        sy += ulpos_signed;
        ey += ulpos_signed;
    }

    if (sx == ex && sy == ey) {
        return NULL;
    }

    int32_t line_width = (ulthick < 0) ? -ulthick : ulthick;
    if (line_width == 0) {
        return NULL;
    }

    _kernel_oserror *err = output_save(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }

    err = output_numberspace(line_width, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("w\n", ps_ws);
    if (err) {
        return err;
    }

    err = output_numberspace(sx, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(sy, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("m\n", ps_ws);
    if (err) {
        return err;
    }

    err = output_numberspace(ex, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(ey, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("l\nS\n", ps_ws);
    if (err) {
        return err;
    }

    return output_restore(ps_job_ws, ps_ws);
}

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
                              const PDriverPDFJobWorkspace *ps_job_ws) {
    uint32_t abs = ps_job_ws->absfontcols;
    if ((abs & 2u) == 0u) {
        return ps_job_ws->fgfontrgb;
    }

    uint32_t gcol = ps_job_ws->fgfontgcol + ps_job_ws->fgfontoff;
    return gcol_lookup(core_job_ws, gcol << 8);
}

static uint32_t font_getbgrgb(const CoreJobWorkspace *core_job_ws,
                              const PDriverPDFJobWorkspace *ps_job_ws) {
    uint32_t abs = ps_job_ws->absfontcols;
    if ((abs & 1u) == 0u) {
        return ps_job_ws->bgfontrgb;
    }

    uint32_t gcol = ps_job_ws->bgfontgcol;
    return gcol_lookup(core_job_ws, gcol << 8);
}

/* Subroutine to print a chunk of rubout box. */
static _kernel_oserror *font_dorubout(uint32_t bbGGRR00,
                                    int32_t left,
                                    int32_t right,
                                CoreGlobalWorkspace *core_ws)
{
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

    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_ws->currentws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;

    err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }

    int32_t width = right - left;
    int32_t height = box_top - box_bottom;
    if (width <= 0 || height <= 0) {
        return NULL;
    }

    err = output_numberspace(left, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(box_bottom, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(width, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(height, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("re\nf\n", ps_ws);
}

static void invalidate_fontstack(FontHandle font,
                                 PDriverPDFJobWorkspace *ps_job_ws) {
#if PSTextSpeedUps
    FontHandle *base = ps_job_ws->currentfonts;
    FontHandle *end = ps_job_ws->currentfontptr;
    if (end < base) {
        return;
    }

    for (uint32_t *ptr = base; ptr <= end; ++ptr) {
        if (*ptr == font) {
            *ptr = 0xFFFFFFFFu;
        }
    }
#else
    FontHandle *current = (FontHandle *)(ps_ws->globaltempws + currentPSfont);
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
#if PDF_FONT_STUB
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    (void)handle;

    if (name == NULL) {
        if (ps_job_ws->declaredfonts == 0xFFFFFFFFu) {
            ps_job_ws->declaredfonts = 0;
        }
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
        idx++;
    }

    uint32_t head = ps_job_ws->declaredfonts;
    if (head == 0xFFFFFFFFu) {
        head = 0;
    }
    *(uint32_t *)(bytes + 0) = head;
    ps_job_ws->declaredfonts = (uint32_t)(uintptr_t)block;
    return NULL;
#else
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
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
#endif
}

/* Invalidate any references to the font handle in the font stack. */
_kernel_oserror *font_losefont(FontHandle font,
                              CoreGlobalWorkspace *core_ws) {
#if PDF_FONT_STUB
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    if (font == 0) {
        font_fontslost(core_ws);
        return NULL;
    }

    invalidate_fontstack(font, ps_job_ws);
    ps_job_ws->fontmapping[font] = 0;
    return NULL;
#else
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    if (font == 0) {
        font_fontslost(core_ws);
        return NULL;
    }

    invalidate_fontstack(font, ps_job_ws, ps_ws);
    ps_job_ws->fontmapping[font] = 0;
    return NULL;
#endif
}

void font_fontslost(CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;

    for (int32_t idx = 255; idx >= 0; --idx) {
        invalidate_fontstack((FontHandle)idx, ps_job_ws);
        ps_job_ws->fontmapping[idx] = 0;
    }
}

/* The string initialisation routine. */
_kernel_oserror *font_stringstart(uint32_t *max_chars_minus1,
                                 uint32_t *passes,
                                CoreGlobalWorkspace *core_ws) {
#if PDF_FONT_STUB
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    if (max_chars_minus1) {
        *max_chars_minus1 = 0xFF00u;
    }
    if (passes) {
        uint32_t passcount = core_ws->fontpaint_initflags & fontpaintflag_rubout;
        if (passcount == 0) {
            passcount = 1;
        }
        *passes = passcount;
    }

#if PSTextSpeedUps
    FontHandle *fontptr = ps_job_ws->currentfontptr;
    if (fontptr != NULL) {
        *fontptr = 0xFFFFFFFFu;
    }
#endif
    return ensure_OScoords(ps_job_ws, ps_ws);
#else
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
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
#endif
}

/* The string finalisation routine. */
_kernel_oserror *font_stringend(CoreGlobalWorkspace *core_ws) {
#if PDF_FONT_STUB
    (void)core_ws;
    return NULL;
#else
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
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
#endif
}

/* The pass initialisation routine. */
_kernel_oserror *font_passstart(uint32_t pass,
                               int32_t handle,
                               CoreGlobalWorkspace *core_ws) {
#if PDF_FONT_STUB
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;

#if !PSTextSpeedUps
    if (pass == 1) {
        uint32_t *current = (uint32_t *)(ps_ws->globaltempws + currentPSfont);
        *current = 0xFFFFFFFFu;
    }
#endif

    _kernel_oserror *err = font_restorecolours(handle, core_ws);
    if (err) {
        return err;
    }
    if (pass == 1) {
        return NULL;
    }

    uint32_t rgb = font_getbgrgb(core_job_ws, ps_job_ws);
    uint32_t *pending = (uint32_t *)(ps_ws->globaltempws + pendingrubout_rgb);
    pending[0] = rgb;
    pending[1] = (uint32_t)core_ws->fontpaint_ruboutbox[0];
    return NULL;
#else
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;
#if PSDebugFont
    err = output_immstring("% font_passstart\n", ps_ws);
    if (err) {
        return err;
    }
#endif

#if !PSTextSpeedUps
    if (pass == 1) {
        uint32_t *current = (uint32_t *)(ps_ws->globaltempws + currentPSfont);
        *current = 0xFFFFFFFFu;
    }
#endif

    err = font_restorecolours(handle, core_ws);
    if (err) {
        return err;
    }
    if (pass == 1) {
        return NULL;
    }

    uint32_t rgb = font_getbgrgb(core_job_ws, ps_job_ws);
    uint32_t *pending = (uint32_t *)(ps_ws->globaltempws + pendingrubout_rgb);
    pending[0] = rgb;
    pending[1] = (uint32_t)core_ws->fontpaint_ruboutbox[0];
    return NULL;
#endif
}

/* The pass finalisation routine. */
_kernel_oserror *font_passend(uint32_t pass,
                             int32_t handle,
                             CoreGlobalWorkspace *core_ws) {
#if PDF_FONT_STUB
    if (pass != 2) {
        return NULL;
    }

    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;

    uint32_t *pending = (uint32_t *)(ps_ws->globaltempws + pendingrubout_rgb);
    uint32_t rgb = pending[0];
    int32_t left = (int32_t)pending[1];
    int32_t right = core_ws->fontpaint_ruboutbox[2];

    return font_dorubout(rgb, left, right, core_ws);
#else
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    if (pass != 2) {
        return NULL;
    }

#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_passend\n", ps_ws);
    if (err) {
        return err;
    }
#endif

    uint32_t *pending = (uint32_t *)(ps_ws->globaltempws + pendingrubout_rgb);
    uint32_t rgb = pending[0];
    int32_t left = (int32_t)pending[1];
    int32_t right = core_ws->fontpaint_ruboutbox[2];

    return font_dorubout(rgb, left, right, core_ws);
#endif
}

/* Printer specific code to handle the painting of a string chunk. */
_kernel_oserror *font_paintchunk(const uint8_t *chunk,
                                int32_t x,
                                int32_t y,
                                uint32_t length,
                                uint32_t pass,
                                CoreGlobalWorkspace *core_ws) {
#if PDF_FONT_STUB
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;

    if (length == 0) {
        return NULL;
    }

    if (pass == 2) {
        uint32_t new_rgb = font_getbgrgb(core_job_ws, ps_job_ws);
        uint32_t *pending = (uint32_t *)(ps_ws->globaltempws + pendingrubout_rgb);
        uint32_t pending_rgb = pending[0];
        int32_t pending_left = (int32_t)pending[1];

        if (new_rgb != pending_rgb) {
            err = font_dorubout(pending_rgb, pending_left, x, core_ws);
            if (err) {
                return err;
            }
            pending[0] = new_rgb;
            pending[1] = (uint32_t)x;
        }
        return NULL;
    }

    uint32_t font_handle = core_ws->fontpaint_font;
    uint32_t flags = core_ws->fontpaint_flags;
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
    const char *pdf_font_name = NULL;

    uint32_t mapped = ps_job_ws->fontmapping[font_handle];
    if (mapped != 0) {
        pdf_font_name = (const char *)(uintptr_t)mapped;
    } else if (ps_job_ws->jobverbose != 0) {
        const char *name_ptr = font_name;
        if (font_locatename(&name_ptr) != 0) {
            pdf_font_name = defaultfont;
        } else {
            pdf_font_name = name_ptr;
        }
    } else {
        const char *match = NULL;
        uint8_t *enum_buf = ps_ws->globaltempws + enumeration_buf;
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
            if (scan_err || size != 0) {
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

        pdf_font_name = (match != NULL) ? match : defaultfont;
        ps_job_ws->fontmapping[font_handle] = (uint32_t)(uintptr_t)pdf_font_name;

        uint32_t r2 = (uint32_t)(uintptr_t)NullString;
        uint32_t r3 = PDriverMiscOp_PS_DF;
        uint32_t r4 = 0;
        (void)XPDriver_MiscOp(0, (void *)pdf_font_name, &r2, &r3, &r4);
    }

    char name_buf[80];
    char makepsfont_name[128];
    const char *resolved_name = font_makepsfont_resolve_name(pdf_font_name,
                                                              flags,
                                                              makepsfont_name,
                                                              (uint32_t)sizeof(makepsfont_name));
    const char *pdf_base_name = font_trim_name(resolved_name, name_buf, sizeof(name_buf));
    uint32_t symbolic = font_is_symbolic(pdf_base_name) ? 1u : 0u;
    const char *mapped_name = font_map_to_pdf_base14(pdf_base_name, &symbolic);
    uint32_t font_flags = symbolic ? 1u : 0u;
    uint32_t resource_id = 0;
    err = pdf_register_font(mapped_name, font_flags, &resource_id, ps_job_ws, ps_ws);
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

    err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }

    int32_t start_x = x;
    int32_t start_y = y;
    int32_t end_x = core_ws->fontpaint_paintendxy[0];
    int32_t end_y = core_ws->fontpaint_paintendxy[1];
    if ((flags & fontpaintflag_reversed) != 0u) {
        start_x = core_ws->fontpaint_paintendxy[0];
        start_y = core_ws->fontpaint_paintendxy[1];
        end_x = x;
        end_y = y;
    }

    int32_t spaceaddX = core_ws->fontpaint_spaceaddX;
    int32_t spaceaddY = core_ws->fontpaint_spaceaddY;
    int32_t charaddX = core_ws->fontpaint_charaddX;
    int32_t charaddY = core_ws->fontpaint_charaddY;
    int32_t ulpos_signed = (int32_t)((int8_t)core_ws->fontpaint_ulpos);
    int32_t ulthick = core_ws->fontpaint_ulthick;

    int needs_positioning = 0;
    if ((flags & fontpaintflag_kern) != 0u) {
        needs_positioning = 1;
    }
    if ((spaceaddX | spaceaddY | charaddX | charaddY) != 0) {
        needs_positioning = 1;
    }

    uint32_t codeunit_bytes = font_codeunit_bytes(flags);
    if (codeunit_bytes == 0u || (length % codeunit_bytes) != 0u) {
        codeunit_bytes = 1u;
    }
    uint32_t codeunit_count = length / codeunit_bytes;
    if (codeunit_count == 0u) {
        codeunit_bytes = 1u;
        codeunit_count = length;
    }

    const uint8_t *render_chunk = chunk;
    uint8_t *render_alloc = NULL;

    if ((flags & fontpaintflag_reversed) != 0u &&
        codeunit_count > 1u &&
        (needs_positioning || codeunit_bytes > 1u)) {
        err = font_make_reversed_units(chunk, length, codeunit_bytes, &render_alloc);
        if (err) {
            return err;
        }
        render_chunk = render_alloc;
    }

    int32_t font_size_16 = size_y;
    if (font_size_16 <= 0) {
        font_size_16 = size_x;
    }
    if (font_size_16 <= 0) {
        font_size_16 = 160;
    }

    err = output_immstring("BT\n/F", ps_ws);
    if (err) {
        goto font_stub_cleanup;
    }
    err = output_number((int32_t)resource_id, ps_ws);
    if (err) {
        goto font_stub_cleanup;
    }
    err = output_character(' ', ps_ws);
    if (err) {
        goto font_stub_cleanup;
    }
    err = output_real(font_size_16, 16, ps_ws);
    if (err) {
        goto font_stub_cleanup;
    }
    err = output_immstring(" Tf\n", ps_ws);
    if (err) {
        goto font_stub_cleanup;
    }

    if (!needs_positioning) {
        if ((flags & fontpaintflag_matrix) != 0u) {
            const int32_t *m = core_ws->fontpaint_matrix;
            int32_t tx = start_x + (m[4] >> 8);
            int32_t ty = start_y + (m[5] >> 8);
            err = font_output_text_matrix(m, tx, ty, ps_ws);
        } else {
            err = font_output_identity_text_matrix(start_x, start_y, ps_ws);
        }
        if (err) {
            goto font_stub_cleanup;
        }

        if ((flags & fontpaintflag_reversed) != 0u) {
            if (render_alloc != NULL) {
                err = output_PSstring(render_chunk, length, ps_ws);
            } else {
                err = output_PSstringBackwards(chunk, length, ps_ws);
            }
        } else {
            err = output_PSstring(chunk, length, ps_ws);
        }
        if (err) {
            goto font_stub_cleanup;
        }

        err = output_immstring("Tj\n", ps_ws);
        if (err) {
            goto font_stub_cleanup;
        }
    } else {
        for (uint32_t i = 0; i < codeunit_count; ++i) {
            int32_t offset_x = 0;
            int32_t offset_y = 0;
            if (i != 0u) {
                uint32_t prefix_len = i * codeunit_bytes;
                err = font_scanstring_prefix(font_handle,
                                             render_chunk,
                                             prefix_len,
                                             flags,
                                             spaceaddX, spaceaddY,
                                             charaddX, charaddY,
                                             &offset_x, &offset_y);
                if (err) {
                    goto font_stub_cleanup;
                }
            }

            int32_t glyph_x = start_x + offset_x;
            int32_t glyph_y = start_y + offset_y;
            if ((flags & fontpaintflag_matrix) != 0u) {
                const int32_t *m = core_ws->fontpaint_matrix;
                int32_t tx = glyph_x + (m[4] >> 8);
                int32_t ty = glyph_y + (m[5] >> 8);
                err = font_output_text_matrix(m, tx, ty, ps_ws);
            } else {
                err = font_output_identity_text_matrix(glyph_x, glyph_y, ps_ws);
            }
            if (err) {
                goto font_stub_cleanup;
            }

            const uint8_t *glyph = render_chunk + (i * codeunit_bytes);
            err = font_output_glyph_tj(glyph, codeunit_bytes, ps_ws);
            if (err) {
                goto font_stub_cleanup;
            }
        }
    }

    err = output_immstring("ET\n", ps_ws);
    if (err) {
        goto font_stub_cleanup;
    }

    if (ulthick != 0) {
        err = font_draw_underline(flags,
                                  start_x, start_y,
                                  end_x, end_y,
                                  ulpos_signed, ulthick,
                                core_ws, ps_job_ws, ps_ws);
        if (err) {
            goto font_stub_cleanup;
        }
    }

font_stub_cleanup:
    if (render_alloc != NULL) {
        (void)XOS_Module(ModHandReason_Free, render_alloc, 0, NULL);
    }
    return err;
#else
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;
#if PSDebugFont
    err = output_immstring("% font_paintchunk\n", ps_ws);
    if (err) {
        return err;
    }
#endif

    if (pass == 2) {
        uint32_t new_rgb = font_getbgrgb(core_job_ws, ps_job_ws);
        uint32_t *pending = (uint32_t *)(ps_ws->globaltempws + pendingrubout_rgb);
        uint32_t pending_rgb = pending[0];
        int32_t pending_left = (int32_t)pending[1];

        if (new_rgb != pending_rgb) {
            err = font_dorubout(handle, core_ws, core_job_ws,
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

    uint32_t font_handle = core_ws->fontpaint_font;
    int font_changed = 0;

#if PSTextSpeedUps
    uint32_t *fontptr = (uint32_t *)(uintptr_t)ps_job_ws->currentfontptr;
    if (fontptr != NULL && *fontptr != font_handle) {
        *fontptr = font_handle;
        font_changed = 1;
    }
#else
    uint32_t *current = (uint32_t *)(ps_ws->globaltempws + currentPSfont);
    if (*current != font_handle) {
        *current = font_handle;
        font_changed = 1;
    }
#endif

    if (font_changed) {
        int32_t size_x = 0;
        int32_t size_y = 0;
        err = XFont_ReadDefn((int32_t)font_handle,
                             (char *)ps_ws->expansionbuffer,
                             0x4C4C5546u,
                             &size_x, &size_y);
        if (err) {
            return err;
        }

        const char *font_name = (const char *)ps_ws->expansionbuffer;
        const char *ps_font_name = NULL;

        uint32_t mapped = ps_job_ws->fontmapping[font_handle];
        if (mapped != 0) {
            ps_font_name = (const char *)(uintptr_t)mapped;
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
            uint8_t *enum_buf = ps_ws->globaltempws + enumeration_buf;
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

            ps_job_ws->fontmapping[font_handle] = (uint32_t)(uintptr_t)ps_font_name;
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
        err = XFont_ScanString((int32_t)font_handle, chunk, 0x180u,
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
        err = XFont_ScanString((int32_t)font_handle, chunk, 0x180u,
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
                err = XFont_ScanString((int32_t)font_handle, chunk, 0x380u,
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
#endif
}

/* The string colour setting routines. */
_kernel_oserror *font_bg(int32_t handle, uint32_t gcol,
                        CoreGlobalWorkspace *core_ws) {
#if PDF_FONT_STUB
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    (void)handle;
    ps_job_ws->absfontcols |= 1u;
    ps_job_ws->bgfontgcol = gcol;
    return NULL;
#else
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_bg\n", ps_ws);
    if (err) {
        return err;
    }
#else
    (void)handle;
    (void)ps_ws;
#endif

    ps_job_ws->absfontcols |= 1u;
    ps_job_ws->bgfontgcol = gcol;
    return NULL;
#endif
}

_kernel_oserror *font_fg(int32_t handle, uint32_t gcol,
                        CoreGlobalWorkspace *core_ws) {
#if PDF_FONT_STUB
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    (void)handle;
    ps_job_ws->absfontcols |= 2u;
    ps_job_ws->fgfontgcol = gcol;
    return NULL;
#else
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("%! font_fg\n", ps_ws);
    if (err) {
        return err;
    }
#else
    (void)handle;
    (void)ps_ws;
#endif

    ps_job_ws->absfontcols |= 2u;
    ps_job_ws->fgfontgcol = gcol;
    return NULL;
#endif
}

_kernel_oserror *font_absbg(int32_t handle, uint32_t bbGGRR00,
                           CoreGlobalWorkspace *core_ws) {
#if PDF_FONT_STUB
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    (void)handle;
    ps_job_ws->absfontcols &= ~1u;
    ps_job_ws->bgfontrgb = bbGGRR00;
    return NULL;
#else
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_absbg\n", ps_ws);
    if (err) {
        return err;
    }
#else
    (void)handle;
    (void)ps_ws;
#endif

    ps_job_ws->absfontcols &= ~1u;
    ps_job_ws->bgfontrgb = bbGGRR00;
    return NULL;
#endif
}

_kernel_oserror *font_absfg(int32_t handle, uint32_t bbGGRR00,
                           CoreGlobalWorkspace *core_ws) {
#if PDF_FONT_STUB
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    (void)handle;
    ps_job_ws->absfontcols &= ~2u;
    ps_job_ws->fgfontrgb = bbGGRR00;
    return NULL;
#else
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_absfg\n", ps_ws);
    if (err) {
        return err;
    }
#else
    (void)handle;
    (void)ps_ws;
#endif

    ps_job_ws->absfontcols &= ~2u;
    ps_job_ws->fgfontrgb = bbGGRR00;
    return NULL;
#endif
}

_kernel_oserror *font_coloffset(int32_t handle, int32_t offset,
                               CoreGlobalWorkspace *core_ws) {
#if PDF_FONT_STUB
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    (void)handle;
    ps_job_ws->fgfontoff = (uint32_t)offset;
    return NULL;
#else
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_coloffset\n", ps_ws);
    if (err) {
        return err;
    }
#else
    (void)handle;
    (void)ps_ws;
#endif

    ps_job_ws->fgfontoff = (uint32_t)offset;
    return NULL;
#endif
}

_kernel_oserror *font_savecolours(int32_t handle,
                                 CoreGlobalWorkspace *core_ws) {
#if PDF_FONT_STUB
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    (void)handle;
    ps_job_ws->absfontcols2 = ps_job_ws->absfontcols;
    ps_job_ws->bgfontrgb2 = ps_job_ws->bgfontrgb;
    ps_job_ws->fgfontrgb2 = ps_job_ws->fgfontrgb;
    ps_job_ws->bgfontgcol2 = ps_job_ws->bgfontgcol;
    ps_job_ws->fgfontgcol2 = ps_job_ws->fgfontgcol;
    ps_job_ws->fgfontoff2 = ps_job_ws->fgfontoff;
    return NULL;
#else
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_savecolours\n", ps_ws);
    if (err) {
        return err;
    }
#else
    (void)handle;
    (void)ps_ws;
#endif

    ps_job_ws->absfontcols2 = ps_job_ws->absfontcols;
    ps_job_ws->bgfontrgb2 = ps_job_ws->bgfontrgb;
    ps_job_ws->fgfontrgb2 = ps_job_ws->fgfontrgb;
    ps_job_ws->bgfontgcol2 = ps_job_ws->bgfontgcol;
    ps_job_ws->fgfontgcol2 = ps_job_ws->fgfontgcol;
    ps_job_ws->fgfontoff2 = ps_job_ws->fgfontoff;
    return NULL;
#endif
}

_kernel_oserror *font_restorecolours(int32_t handle,
                                    CoreGlobalWorkspace *core_ws) {
#if PDF_FONT_STUB
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    (void)handle;
    ps_job_ws->absfontcols = ps_job_ws->absfontcols2;
    ps_job_ws->bgfontrgb = ps_job_ws->bgfontrgb2;
    ps_job_ws->fgfontrgb = ps_job_ws->fgfontrgb2;
    ps_job_ws->bgfontgcol = ps_job_ws->bgfontgcol2;
    ps_job_ws->fgfontgcol = ps_job_ws->fgfontgcol2;
    ps_job_ws->fgfontoff = ps_job_ws->fgfontoff2;
    return NULL;
#else
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    (void)handle;
    (void)ps_ws;

    ps_job_ws->absfontcols = ps_job_ws->absfontcols2;
    ps_job_ws->bgfontrgb = ps_job_ws->bgfontrgb2;
    ps_job_ws->fgfontrgb = ps_job_ws->fgfontrgb2;
    ps_job_ws->bgfontgcol = ps_job_ws->bgfontgcol2;
    ps_job_ws->fgfontgcol = ps_job_ws->fgfontgcol2;
    ps_job_ws->fgfontoff = ps_job_ws->fgfontoff2;
    return NULL;
#endif
}
