#define PDRIVERPS_PRIVATE_NO_COMPAT_MACROS
#include "PDriverPS/Private.h"

#include "PDriverPS/PDriverPS.h"
#include "Core/OS.h"

#include <stddef.h>

/* External helpers (system headers ignored for now). */
_kernel_oserror *pdriver_escape_error(void);

#if Medusa
extern const uint32_t SpriteType_RISCOS5;
extern const uint32_t SpriteType_New8bpp;
#endif

#define ASCII85_POW4 (85u * 85u * 85u * 85u)
#define ASCII85_POW3 (85u * 85u * 85u)
#define ASCII85_POW2 (85u * 85u)

static FileHandle current_handle(PDriverPSGlobalWorkspace *ps_ws) {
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

static _kernel_oserror *output_expansionbuffer(PDriverPSGlobalWorkspace *ps_ws,
                                              int32_t len) {
    return output_stringN((const char *)ps_ws->expansionbuffer, len, 1, 126, ps_ws);
}

/* Output a string of printable characters as a PostScript string, taking care:
 *   (a) not to produce lines of more than 72 characters.
 *   (b) to output characters outside the range ASCII 32-126 as octal escape
 *       sequences.
 *   (c) to output "(", ")" and "\\" as escape sequences.
 */
static _kernel_oserror *output_PSstring_dir(PDriverPSGlobalWorkspace *ps_ws,
                                            const uint8_t *str,
                                            uint32_t len,
                                            int step) {
    _kernel_oserror *err;
    const uint8_t *p = str;
    if (step < 0 && len != 0) {
        p = str + len - 1;
    }
    uint32_t linecount = 1;

    if ((err = bput('(', ps_ws)) != NULL)
        return err;

    while (len-- > 0) {
        if (linecount >= 68) {
            if ((err = bput('\\', ps_ws)) != NULL)
                return err;

            if ((err = bput('\n', ps_ws)) != NULL)
                return err;

            linecount = 0;
            int escaped = 0;
#if PSDebugEscapes
            err = readescapestate(&escaped);
#else
            err = XOS_ReadEscapeState(&escaped);
#endif
            if (err)
                return err;

            if (escaped)
                return pdriver_escape_error();
        }

        uint8_t ch = *p;
        p += step;

        if (ch < ' ' || ch >= 126) {
            linecount += 3;

            if ((err = bput('\\', ps_ws)) != NULL)
                return err;

            if ((err = bput((uint8_t)('0' + (ch >> 6)), ps_ws)) != NULL)
                return err;

            if ((err = bput((uint8_t)('0' + ((ch >> 3) & 0x7)), ps_ws)) != NULL)
                return err;

            ch = (uint8_t)('0' + (ch & 0x7));
            linecount += 1;

            if ((err = bput(ch, ps_ws)) != NULL)
                return err;

            continue;
        }

        if (ch == '\\' || ch == '(' || ch == ')') {
            linecount += 1;

            if ((err = bput('\\', ps_ws)) != NULL)
                return err;
        }

        linecount += 1;

        if ((err = bput(ch, ps_ws)) != NULL)
            return err;
    }

    if ((err = bput(')', ps_ws)) != NULL)
        return err;

    return bput('\n', ps_ws);
}

_kernel_oserror *output_PSstringBackwards(const uint8_t *str,
                                         uint32_t len,
                                         PDriverPSGlobalWorkspace *ps_ws) {
    return output_PSstring_dir(ps_ws, str, len, -1);
}

_kernel_oserror *output_PSstring(const uint8_t *str,
                                uint32_t len,
                            PDriverPSGlobalWorkspace *ps_ws) {
    return output_PSstring_dir(ps_ws, str, len, 1);
}

/* Ensure that we are using the OS co-ordinate system. */
_kernel_oserror *ensure_OScoords(PDriverPSJobWorkspace *ps_job_ws,
                                PDriverPSGlobalWorkspace *ps_ws) {
    if (ps_job_ws->coordsystem != 0) {
        ps_job_ws->coordsystem = 0;
        return output_grestore(ps_job_ws, ps_ws);
    }
    return NULL;
}

/* Ensure that we are using the text co-ordinate system with the correct
 * current font factors.
 */
_kernel_oserror *ensure_textcoords(PDriverPSJobWorkspace *ps_job_ws,
                                  PDriverPSGlobalWorkspace *ps_ws) {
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

static _kernel_oserror *output_savecommon(PDriverPSJobWorkspace *ps_job_ws) {
#if PSTextSpeedUps
    {
        uint32_t *ptr = (uint32_t *)(uintptr_t)ps_job_ws->currentfontptr;
        uint32_t value = *ptr;
        ptr++;
        *ptr = value;
        ps_job_ws->currentfontptr = (FontHandle *)ptr;
    }
#endif

    {
        uint32_t *ptr = (uint32_t *)(uintptr_t)ps_job_ws->currentcolptr;
        uint32_t value = *ptr;
        ptr++;
        *ptr = value;
        ps_job_ws->currentcolptr = (uint32_t)(uintptr_t)ptr;

#if DevelopmentChecks
        if (ptr >= (ps_job_ws->currentcols + 7)) {
            return &saveoverflowdisaster;
        }
#endif
    }

    return NULL;
}

_kernel_oserror *output_save(PDriverPSJobWorkspace *ps_job_ws,
                             PDriverPSGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_immstring("S\n", ps_ws);
    if (err)
        return err;

    return output_savecommon(ps_job_ws);
}

_kernel_oserror *output_gsave(PDriverPSJobWorkspace *ps_job_ws,
                              PDriverPSGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_immstring("GS\n", ps_ws);
    if (err)
        return err;

    return output_savecommon(ps_job_ws);
}

static _kernel_oserror *output_restorecommon(PDriverPSJobWorkspace *ps_job_ws) {
#if PSTextSpeedUps
    {
        uint32_t *ptr = (uint32_t *)(uintptr_t)ps_job_ws->currentfontptr;
        ptr--;
        ps_job_ws->currentfontptr = (FontHandle *)ptr;
    }
#endif

    {
        uint32_t *ptr = (uint32_t *)(uintptr_t)ps_job_ws->currentcolptr;
        ptr--;
        ps_job_ws->currentcolptr = (uint32_t)(uintptr_t)ptr;

#if DevelopmentChecks
        if (ptr < ps_job_ws->currentcols) {
            return &restoreunderflowdisaster;
        }
#endif
    }

    return NULL;
}

_kernel_oserror *output_restore(PDriverPSJobWorkspace *ps_job_ws,
                               PDriverPSGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_immstring("R\n", ps_ws);
    if (err) {
        return err;
    }
    return output_restorecommon(ps_job_ws);
}

_kernel_oserror *output_grestore(PDriverPSJobWorkspace *ps_job_ws,
                                PDriverPSGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_immstring("GR\n", ps_ws);
    if (err) {
        return err;
    }
    return output_restorecommon(ps_job_ws);
}

_kernel_oserror *output_character(char c, PDriverPSGlobalWorkspace *ps_ws) {
    return bput(c, ps_ws);
}

_kernel_oserror *output_immstring(const char *s, PDriverPSGlobalWorkspace *ps_ws) {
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
                              PDriverPSGlobalWorkspace *ps_ws) {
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
                               PDriverPSGlobalWorkspace *ps_ws) {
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

_kernel_oserror *output_immgstring(const char *s, PDriverPSGlobalWorkspace *ps_ws) {
    return output_gstring(s, ps_ws);
}

_kernel_oserror *output_gstring(const char *s, PDriverPSGlobalWorkspace *ps_ws) {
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

_kernel_oserror *output_hexbyte(uint8_t value, PDriverPSGlobalWorkspace *ps_ws) {
    static const char hexdigits[] = "0123456789ABCDEF";
    _kernel_oserror *err = bput((uint8_t)hexdigits[(value >> 4) & 0xF], ps_ws);
    if (err) {
        return err;
    }
    return bput((uint8_t)hexdigits[value & 0xF], ps_ws);
}

_kernel_oserror *output_number(int32_t value, PDriverPSGlobalWorkspace *ps_ws) {
    int32_t len = (int32_t)sizeof(ps_ws->expansionbuffer);
    _kernel_oserror *err = XOS_BinaryToDecimal(value, (char *)ps_ws->expansionbuffer, &len);
    if (err) {
        return err;
    }
    return output_expansionbuffer(ps_ws, len);
}

_kernel_oserror *output_numberspace(int32_t value, PDriverPSGlobalWorkspace *ps_ws) {
    int32_t len = (int32_t)sizeof(ps_ws->expansionbuffer);
    _kernel_oserror *err = XOS_BinaryToDecimal(value, (char *)ps_ws->expansionbuffer, &len);
    if (err) {
        return err;
    }
    ps_ws->expansionbuffer[len++] = ' ';
    return output_expansionbuffer(ps_ws, len);
}

_kernel_oserror *output_coordpair(int32_t x, int32_t y, PDriverPSGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_numberspace(x, ps_ws);
    if (err) {
        return err;
    }
    return output_numberspace(y, ps_ws);
}

_kernel_oserror *output_rgbvalue(uint32_t bbGGRR00, PDriverPSGlobalWorkspace *ps_ws) {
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
_kernel_oserror *output_variable(const char *name, PDriverPSGlobalWorkspace *ps_ws) {
    int32_t len = (int32_t)sizeof(ps_ws->expansionbuffer);
    _kernel_oserror *err = XOS_ReadVarVal(name, (char *)ps_ws->expansionbuffer, &len, 0);
    if (err) {
        return err;
    }
    return output_stringN((const char *)ps_ws->expansionbuffer, len, 32, 126, ps_ws);
}

/* buffered byte output */
_kernel_oserror *bput(char ch, PDriverPSGlobalWorkspace *ps_ws) {
    uint8_t *buf = ps_ws->a85linebuffer;
    uint32_t count = ps_ws->bputNbuff;

    buf[count] = ch;
    count++;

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

    return os_putblock(current_handle(ps_ws), buf, count);
}

_kernel_oserror *bput_flush(PDriverPSGlobalWorkspace *ps_ws) {
    uint32_t count = ps_ws->bputNbuff;
    if (count == 0)
        return NULL;

    uint8_t *buf = ps_ws->a85linebuffer;
    ps_ws->bputNbuff = 0;

    return os_putblock(current_handle(ps_ws), buf, count);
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
_kernel_oserror *ascii85_begin(PDriverPSGlobalWorkspace *ps_ws) {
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
static _kernel_oserror *ascii85_encode(PDriverPSGlobalWorkspace *ps_ws,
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

        _kernel_oserror *err = os_putblock(current_handle(ps_ws), buffer, *columns);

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
_kernel_oserror *ascii85_block(const uint8_t *data, uint32_t length, PDriverPSGlobalWorkspace *ps_ws) {
    uint32_t pending = ps_ws->a85pending;
    uint32_t npending = ps_ws->a85Npending;
    uint32_t columns = ps_ws->a85Ncolumns;
    const uint32_t orig_pending = pending;
    uint8_t *buffer = ps_ws->a85linebuffer;

    for (uint32_t i = 0; i < length; ++i) {
        pending = (pending << 8) | data[i];
        npending += 1;
        if (npending == 4) {
            _kernel_oserror *err = ascii85_encode(ps_ws, buffer, &columns, pending, 4);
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
_kernel_oserror *ascii85_byte(uint8_t value, PDriverPSGlobalWorkspace *ps_ws) {
    const uint32_t orig_pending = ps_ws->a85pending;
    const uint32_t orig_npending = ps_ws->a85Npending;
    uint32_t pending = orig_pending;
    uint32_t npending = orig_npending;
    uint32_t columns = ps_ws->a85Ncolumns;
    uint8_t *buffer = ps_ws->a85linebuffer;

    pending = (pending << 8) | value;
    npending += 1;

    if (npending == 4) {
        _kernel_oserror *err = ascii85_encode(ps_ws, buffer, &columns, pending, 4);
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
_kernel_oserror *ascii85_end(PDriverPSGlobalWorkspace *ps_ws) {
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
        if ((err = ascii85_encode(ps_ws, buffer, &columns, pending, npending)) != NULL)
            return err;
    }

    buffer[columns++] = '~';
    buffer[columns++] = '>';
    buffer[columns++] = '\n';

    if ((err = os_putblock(current_handle(ps_ws), buffer, columns)) != NULL)
        return err;

    ps_ws->a85Ncolumns = 0;
    ps_ws->a85Npending = 0;
    ps_ws->a85pending = 0;

    return NULL;
}
