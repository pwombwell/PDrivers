#include "Core/PDriver.h"

#define PDRIVERPS_PRIVATE_NO_COMPAT_MACROS
#include "Private.h"

#include "PDriverPS.h"

#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include "RLib/OSGBPB.h"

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

static _kernel_oserror *output_expansionbuffer(PDriverWS& ws,
                                              int32_t len) {
    return output_stringN((const char *)ws.expansionbuffer, len, 1, 126, ws);
}

/* Output a string of printable characters as a PostScript string, taking care:
 *   (a) not to produce lines of more than 72 characters.
 *   (b) to output characters outside the range ASCII 32-126 as octal escape
 *       sequences.
 *   (c) to output "(", ")" and "\\" as escape sequences.
 */
static _kernel_oserror *output_PSstring_dir(PDriverWS& ws,
                                            const uint8_t *str,
                                            uint32_t len,
                                            int step) {
    _kernel_oserror *err;
    const uint8_t *p = str;
    if (step < 0 && len != 0) {
        p = str + len - 1;
    }
    uint32_t linecount = 1;

    if ((err = bput('(', ws)) != nullptr)
        return err;

    while (len-- > 0) {
        if (linecount >= 68) {
            if ((err = bput('\\', ws)) != nullptr)
                return err;

            if ((err = bput('\n', ws)) != nullptr)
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

            if ((err = bput('\\', ws)) != nullptr)
                return err;

            if ((err = bput((uint8_t)('0' + (ch >> 6)), ws)) != nullptr)
                return err;

            if ((err = bput((uint8_t)('0' + ((ch >> 3) & 0x7)), ws)) != nullptr)
                return err;

            ch = (uint8_t)('0' + (ch & 0x7));
            linecount += 1;

            if ((err = bput(ch, ws)) != nullptr)
                return err;

            continue;
        }

        if (ch == '\\' || ch == '(' || ch == ')') {
            linecount += 1;

            if ((err = bput('\\', ws)) != nullptr)
                return err;
        }

        linecount += 1;

        if ((err = bput(ch, ws)) != nullptr)
            return err;
    }

    if ((err = bput(')', ws)) != nullptr)
        return err;

    return bput('\n', ws);
}

_kernel_oserror *output_PSstringBackwards(const uint8_t *str,
                                         uint32_t len,
                                         PDriverWS& ws) {
    return output_PSstring_dir(ws, str, len, -1);
}

_kernel_oserror *output_PSstring(const uint8_t *str,
                                uint32_t len,
                            PDriverWS& ws) {
    return output_PSstring_dir(ws, str, len, 1);
}

/* Ensure that we are using the OS co-ordinate system. */
_kernel_oserror *ensure_OScoords(JobWS& jobWS,
                                PDriverWS& ws) {
    if (jobWS.coordsystem != 0) {
        jobWS.coordsystem = 0;
        return output_grestore(jobWS, ws);
    }
    return nullptr;
}

/* Ensure that we are using the text co-ordinate system with the correct
 * current font factors.
 */
_kernel_oserror *ensure_textcoords(JobWS& jobWS,
                                  PDriverWS& ws) {
    int32_t scale_x, scale_y;
    _kernel_oserror *err = XFont_ReadScaleFactor(scale_x, scale_y);
    if (err) {
        return err;
    }

    if (jobWS.coordsystem == 1 &&
        jobWS.coordscaleX == scale_x &&
        jobWS.coordscaleY == scale_y) {
        return nullptr;
    }

    err = ensure_OScoords(jobWS, ws);
    if (err) {
        return err;
    }

    jobWS.coordsystem = 1;
    jobWS.coordscaleX = scale_x;
    jobWS.coordscaleY = scale_y;

    err = output_gsave(jobWS, ws);
    if (err) {
        return err;
    }

    err = output_coordpair(scale_x, scale_y, ws);
    if (err) {
        return err;
    }
    return output_immstring("TS\n", ws);
}

static _kernel_oserror *output_savecommon(JobWS& jobWS) {
#if PSTextSpeedUps
    {
        uint32_t *ptr = (uint32_t *)(uintptr_t)jobWS.currentfontptr;
        uint32_t value = *ptr;
        ptr++;
        *ptr = value;
        jobWS.currentfontptr = (FontHandle *)ptr;
    }
#endif

    {
        uint32_t *ptr = (uint32_t *)(uintptr_t)jobWS.currentcolptr;
        uint32_t value = *ptr;
        ptr++;
        *ptr = value;
        jobWS.currentcolptr = (uint32_t)(uintptr_t)ptr;

#if DevelopmentChecks
        if (ptr >= (jobWS.currentcols + 7)) {
            return &saveoverflowdisaster;
        }
#endif
    }

    return nullptr;
}

_kernel_oserror *output_save(JobWS& jobWS,
                             PDriverWS& ws) {
    _kernel_oserror *err = output_immstring("S\n", ws);
    if (err)
        return err;

    return output_savecommon(jobWS);
}

_kernel_oserror *output_gsave(JobWS& jobWS,
                              PDriverWS& ws) {
    _kernel_oserror *err = output_immstring("GS\n", ws);
    if (err)
        return err;

    return output_savecommon(jobWS);
}

static _kernel_oserror *output_restorecommon(JobWS& jobWS) {
#if PSTextSpeedUps
    {
        uint32_t *ptr = (uint32_t *)(uintptr_t)jobWS.currentfontptr;
        ptr--;
        jobWS.currentfontptr = (FontHandle *)ptr;
    }
#endif

    {
        uint32_t *ptr = (uint32_t *)(uintptr_t)jobWS.currentcolptr;
        ptr--;
        jobWS.currentcolptr = (uint32_t)(uintptr_t)ptr;

#if DevelopmentChecks
        if (ptr < jobWS.currentcols) {
            return &restoreunderflowdisaster;
        }
#endif
    }

    return nullptr;
}

_kernel_oserror *output_restore(JobWS& jobWS,
                               PDriverWS& ws) {
    _kernel_oserror *err = output_immstring("R\n", ws);
    if (err) {
        return err;
    }
    return output_restorecommon(jobWS);
}

_kernel_oserror *output_grestore(JobWS& jobWS,
                                PDriverWS& ws) {
    _kernel_oserror *err = output_immstring("GR\n", ws);
    if (err) {
        return err;
    }
    return output_restorecommon(jobWS);
}

_kernel_oserror *output_character(char c, PDriverWS& ws) {
    return bput(c, ws);
}

_kernel_oserror *output_immstring(const char *s, PDriverWS& ws) {
    _kernel_oserror *err = nullptr;
    while (*s) {
        err = bput((uint8_t)*s++, ws);
        if (err) {
            while (*s) {
                ++s;
            }
            return err;
        }
    }
    return nullptr;
}

_kernel_oserror *output_string(const char *s, uint8_t min, uint8_t max,
                              PDriverWS& ws) {
    const uint8_t range = (uint8_t)(max - min);
    while (*s) {
        uint8_t ch = (uint8_t)*s++;
        if ((uint8_t)(ch - min) > range) {
            return nullptr;
        }
        _kernel_oserror *err = bput(ch, ws);
        if (err) {
            return err;
        }
    }
    return nullptr;
}

_kernel_oserror *output_stringN(const char *s, int32_t len, uint8_t min, uint8_t max,
                               PDriverWS& ws) {
    const uint8_t range = (uint8_t)(max - min);
    for (int32_t i = 0; i < len; ++i) {
        uint8_t ch = (uint8_t)s[i];
        if ((uint8_t)(ch - min) <= range) {
            _kernel_oserror *err = bput(ch, ws);
            if (err) {
                return err;
            }
        }
    }
    return nullptr;
}

_kernel_oserror *output_immgstring(const char *s, PDriverWS& ws) {
    return output_gstring(s, ws);
}

_kernel_oserror *output_gstring(const char *s, PDriverWS& ws) {
    int32_t len = (int32_t)sizeof(ws.expansionbuffer);
    int truncated = 0;
    _kernel_oserror *err = XOS_GSTrans(s, (char *)ws.expansionbuffer, &len, 0, &truncated);
    if (err) {
        return err;
    }
    if (truncated && len > 0) {
        len -= 1;
    }
    return output_expansionbuffer(ws, len);
}

_kernel_oserror *output_hexbyte(uint8_t value, PDriverWS& ws) {
    static const char hexdigits[] = "0123456789ABCDEF";
    _kernel_oserror *err = bput((uint8_t)hexdigits[(value >> 4) & 0xF], ws);
    if (err) {
        return err;
    }
    return bput((uint8_t)hexdigits[value & 0xF], ws);
}

_kernel_oserror *output_number(int32_t value, PDriverWS& ws) {
    int32_t len = (int32_t)sizeof(ws.expansionbuffer);
    _kernel_oserror *err = XOS_BinaryToDecimal(value, (char *)ws.expansionbuffer, &len);
    if (err) {
        return err;
    }
    return output_expansionbuffer(ws, len);
}

_kernel_oserror *output_numberspace(int32_t value, PDriverWS& ws) {
    int32_t len = (int32_t)sizeof(ws.expansionbuffer);
    _kernel_oserror *err = XOS_BinaryToDecimal(value, (char *)ws.expansionbuffer, &len);
    if (err) {
        return err;
    }
    ws.expansionbuffer[len++] = ' ';
    return output_expansionbuffer(ws, len);
}

_kernel_oserror *output_coordpair(int32_t x, int32_t y, PDriverWS& ws) {
    _kernel_oserror *err = output_numberspace(x, ws);
    if (err) {
        return err;
    }
    return output_numberspace(y, ws);
}

_kernel_oserror *output_rgbvalue(uint32_t bbGGRR00, PDriverWS& ws) {
    _kernel_oserror *err = output_numberspace((int32_t)((bbGGRR00 >> 8) & 0xFF), ws);
    if (err) {
        return err;
    }
    err = output_numberspace((int32_t)((bbGGRR00 >> 16) & 0xFF), ws);
    if (err) {
        return err;
    }
    return output_numberspace((int32_t)((bbGGRR00 >> 24) & 0xFF), ws);
}

/* Read the value of a system variable and print it to the output stream.
 * The value must fit in expansionbuffer and will be truncated if it doesn't.
 */
_kernel_oserror *output_variable(const char *name, PDriverWS& ws) {
    int32_t len = sizeof(ws.expansionbuffer);
    int32_t used, context;
    OS::VarType type(OS::VarType_String);
    _kernel_oserror *err = OS::xreadVarVal(name, ws.expansionbuffer, len, 0, type, used, context, type);
    if (err)
        return err;

    return output_stringN(ws.expansionbuffer, len, 32, 126, ws);
}

// buffered byte output
_kernel_oserror *bput(char c, PDriverWS& ws)
{
    char* buf = ws.buffers.bputbuff;
    uint8_t count = ws.bputNbuff;

    buf[count++] = c;

#if PSFlushAtEOL
    if (c != '\n' && count < 90) {
#else
    if (count < 90) {
#endif
        ws.bputNbuff = count;
        return nullptr;
    }

    ws.bputNbuff = 0; // always clear. Who cares if we can't write, eh?

    int unwritten;
    return OSGBPB::xwrite(ws.currenthandle, buf, count, unwritten);
}

_kernel_oserror *bput_flush(PDriverWS& ws)
{
    uint32_t count = ws.bputNbuff;
    if (count == 0)
        return nullptr;

    char* buf = ws.buffers.bputbuff;
    ws.bputNbuff = 0;

    int unwritten;
    return OSGBPB::xwrite(ws.currenthandle, buf, count, unwritten);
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

/* ----- ascii85_begin ----
 * Set up for PostScript ASCII85 encoding.
 */
_kernel_oserror *ascii85_begin(PDriverWS& ws) {
    _kernel_oserror *err = bput_flush(ws);
    if (err) {
        return err;
    }
    ws.a85pending = 0;
    ws.a85Npending = 0;
    ws.a85Ncolumns = 0;
    return nullptr;
}

/* ----- ascii85_encode -----
 * Encode and output count (1..4) bytes to (usually) count+1 base-85 digits.
 * value holds up to 4 bytes, least significant byte is rightmost. columns is
 * the output buffer count; a linefeed is appended and the buffer flushed about
 * every 80 chars.
 */
static _kernel_oserror *ascii85_encode(PDriverWS& ws,
                                       uint8_t* buffer,
                                       uint32_t* columns,
                                       uint32_t value,
                                       uint32_t count)
{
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

        int unwritten;
        _kernel_oserror *err = OSGBPB::xwrite(ws.currenthandle, buffer, *columns, unwritten);

        *columns = 0;

        if (err)
            return err;
    }

    return nullptr;
}

/* ---- ascii85_block ----
 * Output a block of data as PostScript ASCII85 encoded data.
 * data points to the input buffer, length is the number of bytes.
 */
_kernel_oserror *ascii85_block(const uint8_t *data, uint32_t length, PDriverWS& ws) {
    uint32_t pending = ws.a85pending;
    uint32_t npending = ws.a85Npending;
    uint32_t columns = ws.a85Ncolumns;
    const uint32_t orig_pending = pending;
    uint8_t *buffer = ws.buffers.a85linebuffer;

    for (uint32_t i = 0; i < length; ++i) {
        pending = (pending << 8) | data[i];
        npending += 1;
        if (npending == 4) {
            _kernel_oserror *err = ascii85_encode(ws, buffer, &columns, pending, 4);
            pending = 0;
            npending = 0;
            if (err) {
                ws.a85Ncolumns = (uint8_t)columns;
                ws.a85Npending = (uint8_t)npending;
                ws.a85pending = orig_pending;
                return err;
            }
        }
    }

    ws.a85pending = pending;
    ws.a85Npending = (uint8_t)npending;
    ws.a85Ncolumns = (uint8_t)columns;
    return nullptr;
}

/* ---- ascii85_byte ----
 * Output a single byte as PostScript ASCII85 encoded data.
 */
_kernel_oserror *ascii85_byte(uint8_t value, PDriverWS& ws) {
    const uint32_t orig_pending = ws.a85pending;
    const uint32_t orig_npending = ws.a85Npending;
    uint32_t pending = orig_pending;
    uint32_t npending = orig_npending;
    uint32_t columns = ws.a85Ncolumns;
    uint8_t *buffer = ws.buffers.a85linebuffer;

    pending = (pending << 8) | value;
    npending += 1;

    if (npending == 4) {
        _kernel_oserror *err = ascii85_encode(ws, buffer, &columns, pending, 4);
        ws.a85Ncolumns = (uint8_t)columns;
        if (err) {
            ws.a85pending = orig_pending;
            ws.a85Npending = (uint8_t)orig_npending;
            return err;
        }
        pending = 0;
        npending = 0;
    }

    ws.a85pending = pending;
    ws.a85Npending = (uint8_t)npending;
    ws.a85Ncolumns = (uint8_t)columns;
    return nullptr;
}

/* ---- ascii85_end ----
 * Flush and output end of data for ASCII85.
 */
_kernel_oserror *ascii85_end(PDriverWS& ws) {
    uint32_t pending = ws.a85pending;
    uint32_t npending = ws.a85Npending;
    uint32_t columns = ws.a85Ncolumns;
    uint8_t *buffer = ws.buffers.a85linebuffer;
    _kernel_oserror *err;

    if (npending != 0) {
        if (npending < 4) {
            uint32_t shift = (4 - npending) * 8;
            pending <<= shift;
        }
        if ((err = ascii85_encode(ws, buffer, &columns, pending, npending)) != nullptr)
            return err;
    }

    buffer[columns++] = '~';
    buffer[columns++] = '>';
    buffer[columns++] = '\n';

    int unwritten;
    if ((err = OSGBPB::xwrite(ws.currenthandle, buffer, columns, unwritten)) != nullptr)
        return err;

    ws.a85Ncolumns = 0;
    ws.a85Npending = 0;
    ws.a85pending = 0;

    return nullptr;
}
