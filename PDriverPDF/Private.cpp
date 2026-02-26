#define PDRIVERPDF_PRIVATE_NO_COMPAT_MACROS
#include "PDriverPDF/Private.h"

#include "PDriverPDF/PDriverPDF.h"
#include "Core/OS.h"

#include <stddef.h>
#include <string.h>

extern const uint32_t ModHandReason_Claim;
extern const uint32_t ModHandReason_Free;

/* External helpers (system headers ignored for now). */
_kernel_oserror *pdriver_escape_error(void);

#if Medusa
extern const uint32_t SpriteType_RISCOS5;
extern const uint32_t SpriteType_New8bpp;
#endif

static FileHandle current_handle(PDriverPDFGlobalWorkspace *ps_ws) {
    return ps_ws->core.currenthandle;
}

#if PSDebugEscapes
static _kernel_oserror *readescapestate(int *escaped) {
    _kernel_oserror *err = XOS_ReadEscapeState(escaped);
    if (!err) {
        volatile uint32_t *debug_ptr = (volatile uint32_t *)(uintptr_t)0x100000;
        *debug_ptr = (*escaped) ? 1u : 0u;
    }
    return err;
}
#endif

#if DevelopmentChecks
static _kernel_oserror saveoverflowdisaster = {
    0,
    "DISASTER: Too many 'save's or 'gsave's"
};

static _kernel_oserror restoreunderflowdisaster = {
    0,
    "DISASTER: Too many 'restore's or 'grestore's"
};
#endif

static _kernel_oserror *output_expansionbuffer(PDriverPDFGlobalWorkspace *ps_ws,
                                              int32_t len) {
    return output_stringN((const char *)ps_ws->expansionbuffer, len, 1, 126, ps_ws);
}

/* Output a string of printable characters as a PostScript string, taking care:
 *   (a) not to produce lines of more than 72 characters.
 *   (b) to output characters outside the range ASCII 32-126 as octal escape
 *       sequences.
 *   (c) to output "(", ")" and "\\" as escape sequences.
 */
static _kernel_oserror *output_PSstring_dir(PDriverPDFGlobalWorkspace *ps_ws,
                                           const uint8_t *str,
                                           uint32_t len,
                                           int step) {
    _kernel_oserror *err;
    const uint8_t *p = str;
    if (step < 0 && len != 0) {
        p = str + len - 1;
    }
    uint32_t linecount = 1;

    err = bput('(', ps_ws);
    if (err) {
        return err;
    }

    while (len-- > 0) {
        if (linecount >= 68) {
            err = bput('\\', ps_ws);
            if (err) {
                return err;
            }
            err = bput('\n', ps_ws);
            if (err) {
                return err;
            }
            linecount = 0;
            int escaped = 0;
#if PSDebugEscapes
            err = readescapestate(&escaped);
#else
            err = XOS_ReadEscapeState(&escaped);
#endif
            if (err) {
                return err;
            }
            if (escaped) {
                return pdriver_escape_error();
            }
        }

        uint8_t ch = *p;
        p += step;

        if (ch < ' ' || ch >= 126) {
            linecount += 3;
            err = bput('\\', ps_ws);
            if (err) {
                return err;
            }
            err = bput((uint8_t)('0' + (ch >> 6)), ps_ws);
            if (err) {
                return err;
            }
            err = bput((uint8_t)('0' + ((ch >> 3) & 0x7)), ps_ws);
            if (err) {
                return err;
            }
            ch = (uint8_t)('0' + (ch & 0x7));
            linecount += 1;
            err = bput(ch, ps_ws);
            if (err) {
                return err;
            }
            continue;
        }

        if (ch == '\\' || ch == '(' || ch == ')') {
            linecount += 1;
            err = bput('\\', ps_ws);
            if (err) {
                return err;
            }
        }

        linecount += 1;
        err = bput(ch, ps_ws);
        if (err) {
            return err;
        }
    }

    err = bput(')', ps_ws);
    if (err) {
        return err;
    }
    return bput('\n', ps_ws);
}

_kernel_oserror *output_PSstringBackwards(const uint8_t *str,
                                         uint32_t len,
                                         PDriverPDFGlobalWorkspace *ps_ws) {
    return output_PSstring_dir(ps_ws, str, len, -1);
}

_kernel_oserror *output_PSstring(const uint8_t *str,
                                uint32_t len,
                                PDriverPDFGlobalWorkspace *ps_ws) {
    return output_PSstring_dir(ps_ws, str, len, 1);
}

/* Ensure that we are using the OS co-ordinate system. */
_kernel_oserror *ensure_OScoords(PDriverPDFJobWorkspace *ps_job_ws,
                                PDriverPDFGlobalWorkspace *ps_ws) {
    if (ps_job_ws->coordsystem != 0) {
        ps_job_ws->coordsystem = 0;
        return output_grestore(ps_job_ws, ps_ws);
    }
    return NULL;
}

/* Ensure that we are using the text co-ordinate system with the correct
 * current font factors.
 */
_kernel_oserror *ensure_textcoords(PDriverPDFJobWorkspace *ps_job_ws,
                                  PDriverPDFGlobalWorkspace *ps_ws) {
    int32_t scale_x, scale_y;
    _kernel_oserror *err = XFont_ReadScaleFactor(scale_x, scale_y);
    if (err) {
        return err;
    }

    if (ps_job_ws->coordsystem == 1 &&
        ps_job_ws->coordscaleX == scale_x &&
        ps_job_ws->coordscaleY == scale_y) {
        return NULL;
    }

    err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }

    ps_job_ws->coordsystem = 1;
    ps_job_ws->coordscaleX = scale_x;
    ps_job_ws->coordscaleY = scale_y;

    err = output_gsave(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }

    err = output_coordpair(scale_x, scale_y, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("TS\n", ps_ws);
}

static _kernel_oserror *output_savecommon(PDriverPDFJobWorkspace *ps_job_ws) {
#if PSTextSpeedUps
    {
        FontHandle *ptr = (uint32_t *)(uintptr_t)ps_job_ws->currentfontptr;
        FontHandle value = *ptr;
        ptr++;
        *ptr = value;
        ps_job_ws->currentfontptr = ptr;
    }
#endif

    {
        uint32_t *ptr = ps_job_ws->currentcolptr;
        uint32_t value = *ptr;
        ptr++;
        *ptr = value;
        ps_job_ws->currentcolptr = ptr;

#if DevelopmentChecks
        if (ptr >= (ps_job_ws->currentcols + 7)) {
            return &saveoverflowdisaster;
        }
#endif
    }

    return NULL;
}

_kernel_oserror *output_save(PDriverPDFJobWorkspace *ps_job_ws,
                            PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_immstring("q\n", ps_ws);
    if (err) {
        return err;
    }
    return output_savecommon(ps_job_ws);
}

_kernel_oserror *output_gsave(PDriverPDFJobWorkspace *ps_job_ws,
                             PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_immstring("q\n", ps_ws);
    if (err) {
        return err;
    }
    return output_savecommon(ps_job_ws);
}

static _kernel_oserror *output_restorecommon(PDriverPDFJobWorkspace *ps_job_ws) {
#if PSTextSpeedUps
    {
        FontHandle *ptr = ps_job_ws->currentfontptr;
        ptr--;
        ps_job_ws->currentfontptr = ptr;
    }
#endif

    {
        uint32_t *ptr = ps_job_ws->currentcolptr;
        ptr--;
        ps_job_ws->currentcolptr = ptr;

#if DevelopmentChecks
        if (ptr < ps_job_ws->currentcols) {
            return &restoreunderflowdisaster;
        }
#endif
    }

    return NULL;
}

_kernel_oserror *output_restore(PDriverPDFJobWorkspace *ps_job_ws,
                               PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_immstring("Q\n", ps_ws);
    if (err) {
        return err;
    }
    return output_restorecommon(ps_job_ws);
}

_kernel_oserror *output_grestore(PDriverPDFJobWorkspace *ps_job_ws,
                                PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_immstring("Q\n", ps_ws);
    if (err) {
        return err;
    }
    return output_restorecommon(ps_job_ws);
}

_kernel_oserror *output_character(uint8_t ch, PDriverPDFGlobalWorkspace *ps_ws) {
    return bput(ch, ps_ws);
}

_kernel_oserror *output_immstring(const char *s, PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = NULL;
    while (*s) {
        err = bput((uint8_t)*s++, ps_ws);
        if (err) {
            while (*s) {
                ++s;
            }
            return err;
        }
    }
    return NULL;
}

_kernel_oserror *output_string(const char *s, uint8_t min, uint8_t max,
                              PDriverPDFGlobalWorkspace *ps_ws) {
    const uint8_t range = (uint8_t)(max - min);
    while (*s) {
        uint8_t ch = (uint8_t)*s++;
        if ((uint8_t)(ch - min) > range) {
            return NULL;
        }
        _kernel_oserror *err = bput(ch, ps_ws);
        if (err) {
            return err;
        }
    }
    return NULL;
}

_kernel_oserror *output_stringN(const char *s, int32_t len, uint8_t min, uint8_t max,
                               PDriverPDFGlobalWorkspace *ps_ws) {
    const uint8_t range = (uint8_t)(max - min);
    for (int32_t i = 0; i < len; ++i) {
        uint8_t ch = (uint8_t)s[i];
        if ((uint8_t)(ch - min) <= range) {
            _kernel_oserror *err = bput(ch, ps_ws);
            if (err) {
                return err;
            }
        }
    }
    return NULL;
}

_kernel_oserror *output_immgstring(const char *s, PDriverPDFGlobalWorkspace *ps_ws) {
    return output_gstring(s, ps_ws);
}

_kernel_oserror *output_gstring(const char *s, PDriverPDFGlobalWorkspace *ps_ws) {
    int32_t len = (int32_t)sizeof(ps_ws->expansionbuffer);
    int truncated = 0;
    _kernel_oserror *err = XOS_GSTrans(s, (char *)ps_ws->expansionbuffer, &len, 0, &truncated);
    if (err) {
        return err;
    }
    if (truncated && len > 0) {
        len -= 1;
    }
    return output_expansionbuffer(ps_ws, len);
}

_kernel_oserror *output_hexbyte(uint8_t value, PDriverPDFGlobalWorkspace *ps_ws) {
    static const char hexdigits[] = "0123456789ABCDEF";
    _kernel_oserror *err = bput((uint8_t)hexdigits[(value >> 4) & 0xF], ps_ws);
    if (err) {
        return err;
    }
    return bput((uint8_t)hexdigits[value & 0xF], ps_ws);
}

_kernel_oserror *output_number(int32_t value, PDriverPDFGlobalWorkspace *ps_ws) {
    int32_t len = (int32_t)sizeof(ps_ws->expansionbuffer);
    _kernel_oserror *err = XOS_BinaryToDecimal(value, (char *)ps_ws->expansionbuffer, &len);
    if (err) {
        return err;
    }
    return output_expansionbuffer(ps_ws, len);
}

_kernel_oserror *output_numberspace(int32_t value, PDriverPDFGlobalWorkspace *ps_ws) {
    int32_t len = (int32_t)sizeof(ps_ws->expansionbuffer);
    _kernel_oserror *err = XOS_BinaryToDecimal(value, (char *)ps_ws->expansionbuffer, &len);
    if (err) {
        return err;
    }
    ps_ws->expansionbuffer[len++] = ' ';
    return output_expansionbuffer(ps_ws, len);
}

_kernel_oserror *output_real(int32_t numerator,
                            int32_t denominator,
                            PDriverPDFGlobalWorkspace *ps_ws) {
    if (denominator == 0) {
        return output_number(numerator, ps_ws);
    }

    int32_t sign = 0;
    int32_t n = numerator;
    int32_t d = denominator;
    if (n < 0) {
        n = -n;
        sign ^= 1;
    }
    if (d < 0) {
        d = -d;
        sign ^= 1;
    }

    int32_t integer = n / d;
    int32_t rem = n - integer * d;

    _kernel_oserror *err = NULL;
    if (sign) {
        err = output_character('-', ps_ws);
        if (err) {
            return err;
        }
    }

    err = output_number(integer, ps_ws);
    if (err) {
        return err;
    }

    if (rem == 0) {
        return NULL;
    }

    /* 4 decimal places, rounded. */
    int32_t frac = (int32_t)((((int64_t)rem * 10000) + (d / 2)) / d);
    if (frac == 0) {
        return NULL;
    }

    char buf[6];
    buf[0] = '.';
    buf[1] = (char)('0' + (frac / 1000) % 10);
    buf[2] = (char)('0' + (frac / 100) % 10);
    buf[3] = (char)('0' + (frac / 10) % 10);
    buf[4] = (char)('0' + (frac % 10));
    buf[5] = '\0';

    /* Trim trailing zeros. */
    int end = 4;
    while (end > 1 && buf[end] == '0') {
        buf[end] = '\0';
        --end;
    }

    return output_immstring(buf, ps_ws);
}

_kernel_oserror *output_bytes(const uint8_t *data,
                             uint32_t length,
                             PDriverPDFGlobalWorkspace *ps_ws) {
    for (uint32_t i = 0; i < length; ++i) {
        _kernel_oserror *err = bput(data[i], ps_ws);
        if (err) {
            return err;
        }
    }
    return NULL;
}

_kernel_oserror *output_coordpair(int32_t x, int32_t y, PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_numberspace(x, ps_ws);
    if (err) {
        return err;
    }
    return output_numberspace(y, ps_ws);
}

_kernel_oserror *output_rgbvalue(uint32_t bbGGRR00, PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_numberspace((int32_t)((bbGGRR00 >> 8) & 0xFF), ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace((int32_t)((bbGGRR00 >> 16) & 0xFF), ps_ws);
    if (err) {
        return err;
    }
    return output_numberspace((int32_t)((bbGGRR00 >> 24) & 0xFF), ps_ws);
}

/* Read the value of a system variable and print it to the output stream.
 * The value must fit in expansionbuffer and will be truncated if it doesn't.
 */
_kernel_oserror *output_variable(const char *name, PDriverPDFGlobalWorkspace *ps_ws) {
    int32_t len = (int32_t)sizeof(ps_ws->expansionbuffer);
    _kernel_oserror *err = XOS_ReadVarVal(name, (char *)ps_ws->expansionbuffer, &len, 0);
    if (err) {
        return err;
    }
    return output_stringN((const char *)ps_ws->expansionbuffer, len, 32, 126, ps_ws);
}

/* buffered byte output */
_kernel_oserror *bput(char ch, PDriverPDFGlobalWorkspace *ps_ws) {
    PDriverPDFJobWorkspace *pdf_job_ws = (PDriverPDFJobWorkspace *)ps_ws->core.currentws;

    if (pdf_job_ws) {
        pdf_job_ws->pdf_file_offset += 1;
        if (pdf_job_ws->pdf_stream_open != 0) {
            pdf_job_ws->pdf_current_stream_length += 1;
        }
    }

    uint8_t *buf = ps_ws->a85linebuffer;
    uint32_t count = ps_ws->bputNbuff;

    buf[count++] = ch;

#if PSFlushAtEOL
    if (ch != '\n' && count < 90) {
        ps_ws->bputNbuff = (uint8_t)count;
        return NULL;
    }
#else
    if (count < 90) {
        ps_ws->bputNbuff = (uint8_t)count;
        return NULL;
    }
#endif

    ps_ws->bputNbuff = 0;
    return os_putblock(ps_ws->core.currenthandle, buf, count);
}

_kernel_oserror *bput_flush(PDriverPDFGlobalWorkspace *ps_ws) {
    uint32_t length = ps_ws->bputNbuff;
    if (length == 0)
        return NULL;

    uint8_t *buf = ps_ws->a85linebuffer;
    ps_ws->bputNbuff = 0;

    return os_putblock(ps_ws->core.currenthandle, buf, length);
}

typedef struct PdfImageRecord {
    struct PdfImageRecord *next;
    uint32_t obj_id;
    uint32_t width;
    uint32_t height;
    uint32_t length;
    uint32_t flags;
    /* Norcroft C++ front-end does not accept flexible array members. */
    uint8_t data[1];
} PdfImageRecord;

typedef struct PdfFontRecord {
    struct PdfFontRecord *next;
    uint32_t obj_id;
    uint32_t resource_id;
    uint32_t flags;
    /* Norcroft C++ front-end does not accept flexible array members. */
    char name[1];
} PdfFontRecord;

#define ASCII85_POW4 (85u * 85u * 85u * 85u)
#define ASCII85_POW3 (85u * 85u * 85u)
#define ASCII85_POW2 (85u * 85u)

static uint8_t pdf_lower_ascii(uint8_t ch) {
    if (ch >= 'A' && ch <= 'Z') {
        return (uint8_t)(ch + ('a' - 'A'));
    }
    return ch;
}

static int pdf_name_ieq(const char *a, const char *b) {
    if (a == NULL || b == NULL) {
        return 0;
    }
    while (*a != '\0' && *b != '\0') {
        uint8_t ca = pdf_lower_ascii((uint8_t)*a++);
        uint8_t cb = pdf_lower_ascii((uint8_t)*b++);
        if (ca != cb) {
            return 0;
        }
    }
    return (*a == '\0' && *b == '\0');
}

static uint32_t pdf_sanitise_font_name(const char *input,
                                       char *output,
                                       uint32_t output_size) {
    uint32_t out = 0;
    const char *p = input;
    if (p == NULL) {
        p = "Courier";
    }

    if (*p == '/') {
        p++;
    }
    while ((uint8_t)*p > ' ' && *p != '\\' && out + 1 < output_size) {
        uint8_t ch = (uint8_t)*p++;
        if (ch == '*') {
            continue;
        }
        if ((ch >= 'A' && ch <= 'Z') ||
            (ch >= 'a' && ch <= 'z') ||
            (ch >= '0' && ch <= '9') ||
            ch == '-' || ch == '_' || ch == '.') {
            output[out++] = (char)ch;
        } else {
            output[out++] = '-';
        }
    }

    if (out == 0) {
        const char *fallback = "Courier";
        while (*fallback != '\0' && out + 1 < output_size) {
            output[out++] = *fallback++;
        }
    }
    output[out] = '\0';
    return out;
}

static _kernel_oserror *pdf_ensure_offsets(PDriverPDFJobWorkspace *pdf_job_ws, uint32_t obj_id) {
    uint32_t needed = obj_id + 1;
    if (pdf_job_ws->pdf_obj_offsets_cap >= needed) {
        return NULL;
    }

    uint32_t new_cap = pdf_job_ws->pdf_obj_offsets_cap ? pdf_job_ws->pdf_obj_offsets_cap : 64u;
    while (new_cap < needed) {
        new_cap *= 2u;
    }

    void *new_block = NULL;
    _kernel_oserror *err = XOS_Module(ModHandReason_Claim, NULL,
                                     new_cap * sizeof(uint32_t), &new_block);
    if (err) {
        return err;
    }

    memset(new_block, 0, new_cap * sizeof(uint32_t));
    if (pdf_job_ws->pdf_obj_offsets) {
        memcpy(new_block, pdf_job_ws->pdf_obj_offsets,
               pdf_job_ws->pdf_obj_offsets_cap * sizeof(uint32_t));
        (void)XOS_Module(ModHandReason_Free, pdf_job_ws->pdf_obj_offsets, 0, NULL);
    }

    pdf_job_ws->pdf_obj_offsets = (uint32_t *)new_block;
    pdf_job_ws->pdf_obj_offsets_cap = new_cap;
    return NULL;
}

static _kernel_oserror *pdf_ensure_pages(PDriverPDFJobWorkspace *pdf_job_ws) {
    if (pdf_job_ws->pdf_pages_count < pdf_job_ws->pdf_pages_cap) {
        return NULL;
    }

    uint32_t new_cap = pdf_job_ws->pdf_pages_cap ? pdf_job_ws->pdf_pages_cap : 32u;
    new_cap *= 2u;

    void *new_block = NULL;
    _kernel_oserror *err = XOS_Module(ModHandReason_Claim, NULL,
                                     new_cap * sizeof(uint32_t), &new_block);
    if (err) {
        return err;
    }

    if (pdf_job_ws->pdf_pages) {
        memcpy(new_block, pdf_job_ws->pdf_pages,
               pdf_job_ws->pdf_pages_cap * sizeof(uint32_t));
        (void)XOS_Module(ModHandReason_Free, pdf_job_ws->pdf_pages, 0, NULL);
    }

    pdf_job_ws->pdf_pages = (uint32_t *)new_block;
    pdf_job_ws->pdf_pages_cap = new_cap;
    return NULL;
}

static uint32_t pdf_new_object(PDriverPDFJobWorkspace *pdf_job_ws) {
    uint32_t obj = pdf_job_ws->pdf_next_obj;
    pdf_job_ws->pdf_next_obj += 1;
    return obj;
}

static _kernel_oserror *pdf_begin_obj(PDriverPDFJobWorkspace *pdf_job_ws,
                                     PDriverPDFGlobalWorkspace *pdf_ws,
                                     uint32_t obj_id) {
    _kernel_oserror *err = pdf_ensure_offsets(pdf_job_ws, obj_id);
    if (err) {
        return err;
    }
    pdf_job_ws->pdf_obj_offsets[obj_id] = pdf_job_ws->pdf_file_offset;

    err = output_number((int32_t)obj_id, pdf_ws);
    if (err) {
        return err;
    }
    return output_immstring(" 0 obj\n", pdf_ws);
}

static _kernel_oserror *pdf_end_obj(PDriverPDFGlobalWorkspace *pdf_ws) {
    return output_immstring("endobj\n", pdf_ws);
}

static _kernel_oserror *pdf_output_offset10(uint32_t value, PDriverPDFGlobalWorkspace *pdf_ws) {
    char buf[11];
    for (int i = 9; i >= 0; --i) {
        buf[i] = (char)('0' + (value % 10u));
        value /= 10u;
    }
    buf[10] = '\0';
    return output_immstring(buf, pdf_ws);
}

static _kernel_oserror *pdf_output_mp(uint32_t mp_value, PDriverPDFGlobalWorkspace *pdf_ws) {
    uint32_t points = mp_value / 1000u;
    uint32_t rem = mp_value % 1000u;

    _kernel_oserror *err = output_number((int32_t)points, pdf_ws);
    if (err) {
        return err;
    }
    err = output_character('.', pdf_ws);
    if (err) {
        return err;
    }

    char buf[4];
    buf[0] = (char)('0' + (rem / 100u));
    buf[1] = (char)('0' + ((rem / 10u) % 10u));
    buf[2] = (char)('0' + (rem % 10u));
    buf[3] = '\0';
    return output_immstring(buf, pdf_ws);
}

_kernel_oserror *pdf_begin_document(PDriverPDFJobWorkspace *pdf_job_ws,
                                   PDriverPDFGlobalWorkspace *pdf_ws,
                                   const char *title) {
    (void)title;
    pdf_job_ws->pdf_file_offset = 0;
    pdf_job_ws->pdf_next_obj = 1;
    pdf_job_ws->pdf_obj_offsets_cap = 0;
    pdf_job_ws->pdf_obj_offsets = NULL;
    pdf_job_ws->pdf_pages_cap = 0;
    pdf_job_ws->pdf_pages_count = 0;
    pdf_job_ws->pdf_pages = NULL;
    pdf_job_ws->pdf_font_list = NULL;
    pdf_job_ws->pdf_font_next_resource_id = 1;
    pdf_job_ws->pdf_image_list = NULL;
    pdf_job_ws->pdf_stream_open = 0;
    pdf_job_ws->pdf_in_content = 0;
    pdf_job_ws->pdf_in_page = 0;

    pdf_job_ws->pdf_pages_obj = pdf_new_object(pdf_job_ws);
    pdf_job_ws->pdf_catalog_obj = pdf_new_object(pdf_job_ws);
    pdf_job_ws->pdf_resources_obj = pdf_new_object(pdf_job_ws);

    return output_immstring("%PDF-1.4\n", pdf_ws);
}

_kernel_oserror *pdf_begin_page(PDriverPDFJobWorkspace *pdf_job_ws,
                               PDriverPDFGlobalWorkspace *pdf_ws,
                               int32_t left,
                               int32_t bottom,
                               int32_t right,
                               int32_t top) {
    (void)left;
    (void)bottom;

    pdf_job_ws->pdf_page_left = left;
    pdf_job_ws->pdf_page_bottom = bottom;
    pdf_job_ws->pdf_page_right = right;
    pdf_job_ws->pdf_page_top = top;

    pdf_job_ws->pdf_current_page_obj = pdf_new_object(pdf_job_ws);
    pdf_job_ws->pdf_current_contents_obj = pdf_new_object(pdf_job_ws);
    pdf_job_ws->pdf_current_length_obj = pdf_new_object(pdf_job_ws);

    _kernel_oserror *err = pdf_ensure_pages(pdf_job_ws);
    if (err) {
        return err;
    }
    pdf_job_ws->pdf_pages[pdf_job_ws->pdf_pages_count++] = pdf_job_ws->pdf_current_page_obj;

    err = pdf_begin_obj(pdf_job_ws, pdf_ws, pdf_job_ws->pdf_current_page_obj);
    if (err) {
        return err;
    }
    err = output_immstring("<< /Type /Page /Parent ", pdf_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)pdf_job_ws->pdf_pages_obj, pdf_ws);
    if (err) {
        return err;
    }
    err = output_immstring(" 0 R /MediaBox [0 0 ", pdf_ws);
    if (err) {
        return err;
    }
    err = pdf_output_mp((uint32_t)right, pdf_ws);
    if (err) {
        return err;
    }
    err = output_character(' ', pdf_ws);
    if (err) {
        return err;
    }
    err = pdf_output_mp((uint32_t)top, pdf_ws);
    if (err) {
        return err;
    }
    err = output_immstring("] /Contents ", pdf_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)pdf_job_ws->pdf_current_contents_obj, pdf_ws);
    if (err) {
        return err;
    }
    err = output_immstring(" 0 R /Resources ", pdf_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)pdf_job_ws->pdf_resources_obj, pdf_ws);
    if (err) {
        return err;
    }
    err = output_immstring(" 0 R >>\n", pdf_ws);
    if (err) {
        return err;
    }
    err = pdf_end_obj(pdf_ws);
    if (err) {
        return err;
    }

    err = pdf_begin_obj(pdf_job_ws, pdf_ws, pdf_job_ws->pdf_current_contents_obj);
    if (err) {
        return err;
    }
    err = output_immstring("<< /Length ", pdf_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)pdf_job_ws->pdf_current_length_obj, pdf_ws);
    if (err) {
        return err;
    }
    err = output_immstring(" 0 R >>\nstream\n", pdf_ws);
    if (err) {
        return err;
    }

    pdf_job_ws->pdf_current_stream_length = 0;
    pdf_job_ws->pdf_stream_open = 1;
    pdf_job_ws->pdf_in_page = 1;

    /* Scale OS units to points: 1/180 inch -> 0.4 pt. */
    err = output_immstring("q\n0.4 0 0 0.4 0 0 cm\n", pdf_ws);
    if (err) {
        return err;
    }
    return NULL;
}

_kernel_oserror *pdf_end_page(PDriverPDFJobWorkspace *pdf_job_ws,
                             PDriverPDFGlobalWorkspace *pdf_ws) {
    if (pdf_job_ws->pdf_in_page == 0)
        return NULL;

    _kernel_oserror *err = output_immstring("Q\n", pdf_ws);
    if (err) {
        return err;
    }

    pdf_job_ws->pdf_stream_open = 0;
    err = output_immstring("endstream\nendobj\n", pdf_ws);
    if (err) {
        return err;
    }

    err = pdf_begin_obj(pdf_job_ws, pdf_ws, pdf_job_ws->pdf_current_length_obj);
    if (err) {
        return err;
    }
    err = output_number((int32_t)pdf_job_ws->pdf_current_stream_length, pdf_ws);
    if (err) {
        return err;
    }
    err = output_immstring("\n", pdf_ws);
    if (err) {
        return err;
    }
    err = pdf_end_obj(pdf_ws);
    if (err) {
        return err;
    }

    pdf_job_ws->pdf_in_page = 0;
    return NULL;
}

_kernel_oserror *pdf_register_image(int32_t handle,
                                   PDriverPDFJobWorkspace *pdf_job_ws,
                                   PDriverPDFGlobalWorkspace *pdf_ws,
                                   const uint8_t *jpeg,
                                   uint32_t length,
                                   uint32_t width,
                                   uint32_t height,
                                   uint32_t color_flags,
                                   uint32_t *xobj_name_out) {
    (void)handle;
    (void)pdf_ws;

    const uint32_t record_size =
        (uint32_t)offsetof(PdfImageRecord, data) + length;
    void *block = NULL;
    _kernel_oserror *err = XOS_Module(ModHandReason_Claim, NULL, record_size, &block);
    if (err) {
        return err;
    }

    PdfImageRecord *rec = (PdfImageRecord *)block;
    rec->obj_id = pdf_new_object(pdf_job_ws);
    rec->width = width;
    rec->height = height;
    rec->length = length;
    rec->flags = color_flags;
    rec->next = (PdfImageRecord *)pdf_job_ws->pdf_image_list;
    memcpy(rec->data, jpeg, length);
    pdf_job_ws->pdf_image_list = rec;

    if (xobj_name_out) {
        *xobj_name_out = rec->obj_id;
    }
    return NULL;
}

_kernel_oserror *pdf_register_font(int32_t handle,
                                  PDriverPDFJobWorkspace *pdf_job_ws,
                                  PDriverPDFGlobalWorkspace *pdf_ws,
                                  const char *font_name,
                                  uint32_t flags,
                                  uint32_t *resource_id_out) {
    (void)handle;
    (void)pdf_ws;

    char normalised[80];
    pdf_sanitise_font_name(font_name, normalised, (uint32_t)sizeof(normalised));

    if (pdf_name_ieq(normalised, "Symbol") ||
        pdf_name_ieq(normalised, "ZapfDingbats")) {
        flags |= 1u;
    }

    PdfFontRecord *rec = (PdfFontRecord *)pdf_job_ws->pdf_font_list;
    while (rec) {
        if (rec->flags == flags && strcmp(rec->name, normalised) == 0) {
            if (resource_id_out) {
                *resource_id_out = rec->resource_id;
            }
            return NULL;
        }
        rec = rec->next;
    }

    uint32_t name_len = (uint32_t)strlen(normalised);
    uint32_t record_size =
        (uint32_t)offsetof(PdfFontRecord, name) + name_len + 1u;
    void *block = NULL;
    _kernel_oserror *err = XOS_Module(ModHandReason_Claim, NULL, record_size, &block);
    if (err) {
        return err;
    }

    PdfFontRecord *new_rec = (PdfFontRecord *)block;
    new_rec->obj_id = pdf_new_object(pdf_job_ws);
    new_rec->resource_id = pdf_job_ws->pdf_font_next_resource_id++;
    new_rec->flags = flags;
    new_rec->next = (PdfFontRecord *)pdf_job_ws->pdf_font_list;
    memcpy(new_rec->name, normalised, name_len + 1u);
    pdf_job_ws->pdf_font_list = new_rec;

    if (resource_id_out) {
        *resource_id_out = new_rec->resource_id;
    }
    return NULL;
}

static _kernel_oserror *pdf_output_images(PDriverPDFJobWorkspace *pdf_job_ws,
                                          PDriverPDFGlobalWorkspace *pdf_ws) {
    PdfImageRecord *rec = (PdfImageRecord *)pdf_job_ws->pdf_image_list;
    while (rec) {
        _kernel_oserror *err = pdf_begin_obj(pdf_job_ws, pdf_ws, rec->obj_id);
        if (err) {
            return err;
        }
        err = output_immstring("<< /Type /XObject /Subtype /Image /Width ", pdf_ws);
        if (err) {
            return err;
        }
        err = output_number((int32_t)rec->width, pdf_ws);
        if (err) {
            return err;
        }
        err = output_immstring(" /Height ", pdf_ws);
        if (err) {
            return err;
        }
        err = output_number((int32_t)rec->height, pdf_ws);
        if (err) {
            return err;
        }
        err = output_immstring(" /ColorSpace ", pdf_ws);
        if (err) {
            return err;
        }
        if ((rec->flags & 1u) != 0u) {
            err = output_immstring("/DeviceGray", pdf_ws);
        } else {
            err = output_immstring("/DeviceRGB", pdf_ws);
        }
        if (err) {
            return err;
        }
        err = output_immstring(" /BitsPerComponent 8 /Filter /DCTDecode /Length ", pdf_ws);
        if (err) {
            return err;
        }
        err = output_number((int32_t)rec->length, pdf_ws);
        if (err) {
            return err;
        }
        err = output_immstring(" >>\nstream\n", pdf_ws);
        if (err) {
            return err;
        }
        err = output_bytes(rec->data, rec->length, pdf_ws);
        if (err) {
            return err;
        }
        err = output_immstring("\nendstream\n", pdf_ws);
        if (err) {
            return err;
        }
        err = pdf_end_obj(pdf_ws);
        if (err) {
            return err;
        }
        rec = rec->next;
    }
    return NULL;
}

static _kernel_oserror *pdf_output_fonts(PDriverPDFJobWorkspace *pdf_job_ws,
                                         PDriverPDFGlobalWorkspace *pdf_ws) {
    PdfFontRecord *rec = (PdfFontRecord *)pdf_job_ws->pdf_font_list;
    while (rec) {
        _kernel_oserror *err = pdf_begin_obj(pdf_job_ws, pdf_ws, rec->obj_id);
        if (err) {
            return err;
        }
        err = output_immstring("<< /Type /Font /Subtype /Type1 /BaseFont /", pdf_ws);
        if (err) {
            return err;
        }
        err = output_immstring(rec->name, pdf_ws);
        if (err) {
            return err;
        }
        if ((rec->flags & 1u) == 0u) {
            err = output_immstring(" /Encoding /WinAnsiEncoding", pdf_ws);
            if (err) {
                return err;
            }
        }
        err = output_immstring(" >>\n", pdf_ws);
        if (err) {
            return err;
        }
        err = pdf_end_obj(pdf_ws);
        if (err) {
            return err;
        }
        rec = rec->next;
    }
    return NULL;
}

static _kernel_oserror *pdf_output_resources(PDriverPDFJobWorkspace *pdf_job_ws,
                                            PDriverPDFGlobalWorkspace *pdf_ws) {
    _kernel_oserror *err = pdf_begin_obj(pdf_job_ws, pdf_ws,
                                        pdf_job_ws->pdf_resources_obj);
    if (err) {
        return err;
    }

    err = output_immstring("<< /ProcSet [/PDF /Text /ImageB /ImageC /ImageI]", pdf_ws);
    if (err) {
        return err;
    }

    PdfFontRecord *font = (PdfFontRecord *)pdf_job_ws->pdf_font_list;
    if (font) {
        err = output_immstring(" /Font <<", pdf_ws);
        if (err) {
            return err;
        }
        while (font) {
            err = output_immstring(" /F", pdf_ws);
            if (err) {
                return err;
            }
            err = output_number((int32_t)font->resource_id, pdf_ws);
            if (err) {
                return err;
            }
            err = output_immstring(" ", pdf_ws);
            if (err) {
                return err;
            }
            err = output_number((int32_t)font->obj_id, pdf_ws);
            if (err) {
                return err;
            }
            err = output_immstring(" 0 R", pdf_ws);
            if (err) {
                return err;
            }
            font = font->next;
        }
        err = output_immstring(" >>", pdf_ws);
        if (err) {
            return err;
        }
    }

    PdfImageRecord *rec = (PdfImageRecord *)pdf_job_ws->pdf_image_list;
    if (rec) {
        err = output_immstring(" /XObject <<", pdf_ws);
        if (err) {
            return err;
        }
        while (rec) {
            err = output_immstring(" /Im", pdf_ws);
            if (err) {
                return err;
            }
            err = output_number((int32_t)rec->obj_id, pdf_ws);
            if (err) {
                return err;
            }
            err = output_immstring(" ", pdf_ws);
            if (err) {
                return err;
            }
            err = output_number((int32_t)rec->obj_id, pdf_ws);
            if (err) {
                return err;
            }
            err = output_immstring(" 0 R", pdf_ws);
            if (err) {
                return err;
            }
            rec = rec->next;
        }
        err = output_immstring(" >>", pdf_ws);
        if (err) {
            return err;
        }
    }

    err = output_immstring(" >>\n", pdf_ws);
    if (err) {
        return err;
    }
    return pdf_end_obj(pdf_ws);
}

_kernel_oserror *pdf_end_document(PDriverPDFJobWorkspace *pdf_job_ws,
                                 PDriverPDFGlobalWorkspace *pdf_ws) {
    if (pdf_job_ws->pdf_in_page) {
        _kernel_oserror *err = pdf_end_page(pdf_job_ws, pdf_ws);
        if (err) {
            return err;
        }
    }

    _kernel_oserror *err = pdf_output_images(pdf_job_ws, pdf_ws);
    if (err) {
        return err;
    }
    err = pdf_output_fonts(pdf_job_ws, pdf_ws);
    if (err) {
        return err;
    }
    err = pdf_output_resources(pdf_job_ws, pdf_ws);
    if (err) {
        return err;
    }

    {
        PdfImageRecord *rec = (PdfImageRecord *)pdf_job_ws->pdf_image_list;
        while (rec) {
            PdfImageRecord *next = rec->next;
            (void)XOS_Module(ModHandReason_Free, rec, 0, NULL);
            rec = next;
        }
        pdf_job_ws->pdf_image_list = NULL;
    }
    {
        PdfFontRecord *rec = (PdfFontRecord *)pdf_job_ws->pdf_font_list;
        while (rec) {
            PdfFontRecord *next = rec->next;
            (void)XOS_Module(ModHandReason_Free, rec, 0, NULL);
            rec = next;
        }
        pdf_job_ws->pdf_font_list = NULL;
    }

    err = pdf_begin_obj(pdf_job_ws, pdf_ws, pdf_job_ws->pdf_pages_obj);
    if (err) {
        return err;
    }
    err = output_immstring("<< /Type /Pages /Kids [", pdf_ws);
    if (err) {
        return err;
    }
    for (uint32_t i = 0; i < pdf_job_ws->pdf_pages_count; ++i) {
        err = output_number((int32_t)pdf_job_ws->pdf_pages[i], pdf_ws);
        if (err) {
            return err;
        }
        err = output_immstring(" 0 R ", pdf_ws);
        if (err) {
            return err;
        }
    }
    err = output_immstring("] /Count ", pdf_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)pdf_job_ws->pdf_pages_count, pdf_ws);
    if (err) {
        return err;
    }
    err = output_immstring(" >>\n", pdf_ws);
    if (err) {
        return err;
    }
    err = pdf_end_obj(pdf_ws);
    if (err) {
        return err;
    }

    err = pdf_begin_obj(pdf_job_ws, pdf_ws, pdf_job_ws->pdf_catalog_obj);
    if (err) {
        return err;
    }
    err = output_immstring("<< /Type /Catalog /Pages ", pdf_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)pdf_job_ws->pdf_pages_obj, pdf_ws);
    if (err) {
        return err;
    }
    err = output_immstring(" 0 R >>\n", pdf_ws);
    if (err) {
        return err;
    }
    err = pdf_end_obj(pdf_ws);
    if (err) {
        return err;
    }

    uint32_t xref_start = pdf_job_ws->pdf_file_offset;
    err = output_immstring("xref\n0 ", pdf_ws);
    if (err) {
        return err;
    }
    uint32_t obj_count = pdf_job_ws->pdf_next_obj - 1;
    err = output_number((int32_t)(obj_count + 1), pdf_ws);
    if (err) {
        return err;
    }
    err = output_immstring("\n0000000000 65535 f \n", pdf_ws);
    if (err) {
        return err;
    }
    for (uint32_t i = 1; i <= obj_count; ++i) {
        err = pdf_output_offset10(pdf_job_ws->pdf_obj_offsets[i], pdf_ws);
        if (err) {
            return err;
        }
        err = output_immstring(" 00000 n \n", pdf_ws);
        if (err) {
            return err;
        }
    }

    err = output_immstring("trailer\n<< /Size ", pdf_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)(obj_count + 1), pdf_ws);
    if (err) {
        return err;
    }
    err = output_immstring(" /Root ", pdf_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)pdf_job_ws->pdf_catalog_obj, pdf_ws);
    if (err) {
        return err;
    }
    err = output_immstring(" 0 R >>\nstartxref\n", pdf_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)xref_start, pdf_ws);
    if (err) {
        return err;
    }
    err = output_immstring("\n%%EOF\n", pdf_ws);
    if (err) {
        return err;
    }

    return bput_flush(pdf_ws);
}

/* Subroutine to multiply two single precision signed numbers together and
 * get a double precision result.
 */
void arith_dpmult(int32_t a, int32_t b, int32_t *lo, int32_t *hi) {
    int64_t result = (int64_t)a * (int64_t)b;
    if (lo) {
        *lo = (int32_t)result;
    }
    if (hi) {
        *hi = (int32_t)(result >> 32);
    }
}

/* Subroutine to divide a double precision signed number by a single precision
 * unsigned number, yielding a single precision signed result. Quotient and
 * remainder are calculated on "round to minus infinity" rules.
 */
void arith_dpdivmod(int32_t dividend_lo, int32_t dividend_hi, uint32_t divisor,
                    int32_t *quotient, uint32_t *remainder) {
    int64_t dividend = ((int64_t)dividend_hi << 32) | (uint32_t)dividend_lo;
    int64_t q = dividend / (int64_t)divisor;
    int64_t r = dividend % (int64_t)divisor;

    if (r < 0) {
        r += divisor;
        q -= 1;
    }

    if (quotient) {
        *quotient = (int32_t)q;
    }
    if (remainder) {
        *remainder = (uint32_t)r;
    }
}

#if Medusa
/* Massage a sprite mode word (in R6) into a similar DPI mode word but which
 * is 8bpp for greyscaling purposes.
 */
uint32_t medusa_same_dpi_g256_mode(uint32_t mode_word) {
    uint32_t r6 = mode_word;
    uint32_t lr = r6 & (0xFu << 27);

    if (lr != (SpriteType_RISCOS5 << 27)) {
        r6 &= ~(0x1Fu << 27);
        r6 |= (SpriteType_New8bpp << 27);
        return r6;
    }

    uint32_t base = 180;
    uint32_t xdpi = (r6 >> 4) & 3u;
    uint32_t ydpi = (r6 >> 6) & 3u;
    xdpi = base >> xdpi;
    ydpi = base >> ydpi;

    r6 = (SpriteType_New8bpp << 27);
    r6 |= (xdpi << 1);
    r6 |= (ydpi << 14);
    r6 |= 1;
    return r6;
}
#endif

/* ----- ascii85_begin ----
 * Set up for PostScript ASCII85 encoding.
 */
_kernel_oserror *ascii85_begin(PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = bput_flush(ps_ws);
    if (err) {
        return err;
    }
    ps_ws->a85pending = 0;
    ps_ws->a85Npending = 0;
    ps_ws->a85Ncolumns = 0;
    return NULL;
}

/* ----- ascii85_encode -----
 * Encode and output count (1..4) bytes to (usually) count+1 base-85 digits.
 * value holds up to 4 bytes, least significant byte is rightmost. columns is
 * the output buffer count; a linefeed is appended and the buffer flushed about
 * every 80 chars.
 */
static _kernel_oserror *ascii85_encode(int32_t handle,
                                      uint8_t *buffer,
                                      uint32_t *columns,
                                      uint32_t value,
                                      uint32_t count) {
    if (value == 0 && count == 4) {
        buffer[(*columns)++] = 'z';
    } else {
        uint32_t v = value;
        uint32_t digits[5];
        digits[0] = v / ASCII85_POW4;
        v %= ASCII85_POW4;
        digits[1] = v / ASCII85_POW3;
        v %= ASCII85_POW3;
        digits[2] = v / ASCII85_POW2;
        v %= ASCII85_POW2;
        digits[3] = v / 85u;
        digits[4] = v % 85u;

        for (uint32_t i = 0; i < count + 1; ++i) {
            buffer[(*columns)++] = (uint8_t)('!' + digits[i]);
        }
    }

    if (*columns >= 80) {
        buffer[(*columns)++] = '\n';
        
        _kernel_oserror *err = os_putblock(handle, buffer, *columns);

        *columns = 0;

        if (err)
            return err;
    }

    return NULL;
}

/* ---- ascii85_block ----
 * Output a block of data as PostScript ASCII85 encoded data.
 * data points to the input buffer, length is the number of bytes.
 */
_kernel_oserror *ascii85_block(const uint8_t *data, uint32_t length,
                              PDriverPDFGlobalWorkspace *ps_ws) {
    FileHandle handle = current_handle(ps_ws);
    uint32_t pending = ps_ws->a85pending;
    uint32_t npending = ps_ws->a85Npending;
    uint32_t columns = ps_ws->a85Ncolumns;
    const uint32_t orig_pending = pending;
    uint8_t *buffer = ps_ws->a85linebuffer;

    for (uint32_t i = 0; i < length; ++i) {
        pending = (pending << 8) | data[i];
        npending += 1;
        if (npending == 4) {
            _kernel_oserror *err = ascii85_encode(handle, buffer, &columns, pending, 4);
            pending = 0;
            npending = 0;
            if (err) {
                ps_ws->a85Ncolumns = (uint8_t)columns;
                ps_ws->a85Npending = (uint8_t)npending;
                ps_ws->a85pending = orig_pending;
                return err;
            }
        }
    }

    ps_ws->a85pending = pending;
    ps_ws->a85Npending = (uint8_t)npending;
    ps_ws->a85Ncolumns = (uint8_t)columns;
    return NULL;
}

/* ---- ascii85_byte ----
 * Output a single byte as PostScript ASCII85 encoded data.
 */
_kernel_oserror *ascii85_byte(uint8_t value, PDriverPDFGlobalWorkspace *ps_ws) {
    FileHandle handle = current_handle(ps_ws);
    const uint32_t orig_pending = ps_ws->a85pending;
    const uint32_t orig_npending = ps_ws->a85Npending;
    uint32_t pending = orig_pending;
    uint32_t npending = orig_npending;
    uint32_t columns = ps_ws->a85Ncolumns;
    uint8_t *buffer = ps_ws->a85linebuffer;

    pending = (pending << 8) | value;
    npending += 1;

    if (npending == 4) {
        _kernel_oserror *err = ascii85_encode(handle, buffer, &columns, pending, 4);
        ps_ws->a85Ncolumns = (uint8_t)columns;
        if (err) {
            ps_ws->a85pending = orig_pending;
            ps_ws->a85Npending = (uint8_t)orig_npending;
            return err;
        }
        pending = 0;
        npending = 0;
    }

    ps_ws->a85pending = pending;
    ps_ws->a85Npending = (uint8_t)npending;
    ps_ws->a85Ncolumns = (uint8_t)columns;
    return NULL;
}

/* ---- ascii85_end ----
 * Flush and output end of data for ASCII85.
 */
_kernel_oserror *ascii85_end(PDriverPDFGlobalWorkspace *ps_ws) {
    FileHandle handle = current_handle(ps_ws);
    uint32_t pending = ps_ws->a85pending;
    uint32_t npending = ps_ws->a85Npending;
    uint32_t columns = ps_ws->a85Ncolumns;
    uint8_t *buffer = ps_ws->a85linebuffer;
    _kernel_oserror *err;

    if (npending != 0) {
        if (npending < 4) {
            uint32_t shift = (4 - npending) * 8;
            pending <<= shift;
        }
        if ((err = ascii85_encode(handle, buffer, &columns, pending, npending)) != NULL)
            return err;
    }

    buffer[columns++] = '~';
    buffer[columns++] = '>';
    buffer[columns++] = '\n';

    if ((err = os_putblock(handle, buffer, columns)) != NULL)
        return err;

    ps_ws->a85Ncolumns = 0;
    ps_ws->a85Npending = 0;
    ps_ws->a85pending = 0;

    return NULL;
}
