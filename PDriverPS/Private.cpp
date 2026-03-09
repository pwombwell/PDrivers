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
                                         PDriverWS& ws)
{
    return output_PSstring_dir(ws, str, len, -1);
}

_kernel_oserror *output_PSstring(const uint8_t *str,
                                uint32_t len,
                            PDriverWS& ws)
{
    return output_PSstring_dir(ws, str, len, 1);
}

/* Ensure that we are using the OS co-ordinate system. */
_kernel_oserror *ensure_OScoords(JobWS& jobWS,
                                PDriverWS& ws)
{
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
                                  PDriverWS& ws)
{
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

static _kernel_oserror *output_savecommon(JobWS& jobWS)
{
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
                             PDriverWS& ws)
{
    _kernel_oserror *err = output_immstring("S\n", ws);
    if (err)
        return err;

    return output_savecommon(jobWS);
}

_kernel_oserror *output_gsave(JobWS& jobWS,
                              PDriverWS& ws)
{
    _kernel_oserror *err = output_immstring("GS\n", ws);
    if (err)
        return err;

    return output_savecommon(jobWS);
}

static _kernel_oserror *output_restorecommon(JobWS& jobWS)
{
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
                               PDriverWS& ws)
{
    _kernel_oserror *err = output_immstring("R\n", ws);
    if (err) {
        return err;
    }
    return output_restorecommon(jobWS);
}

_kernel_oserror *output_grestore(JobWS& jobWS,
                                PDriverWS& ws)
{
    _kernel_oserror *err = output_immstring("GR\n", ws);
    if (err) {
        return err;
    }
    return output_restorecommon(jobWS);
}

_kernel_oserror *output_character(char c, PDriverWS& ws)
{
    return bput(c, ws);
}

_kernel_oserror *output_immstring(const char *s, PDriverWS& ws)
{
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
                              PDriverWS& ws)
{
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
                               PDriverWS& ws)
{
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

_kernel_oserror *output_immgstring(const char *s, PDriverWS& ws)
{
    return output_gstring(s, ws);
}

_kernel_oserror *output_gstring(const char *s, PDriverWS& ws)
{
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

_kernel_oserror *output_hexbyte(uint8_t value, PDriverWS& ws)
{
    static const char hexdigits[] = "0123456789ABCDEF";
    _kernel_oserror *err = bput((uint8_t)hexdigits[(value >> 4) & 0xF], ws);
    if (err) {
        return err;
    }
    return bput((uint8_t)hexdigits[value & 0xF], ws);
}

_kernel_oserror *output_number(int32_t value, PDriverWS& ws)
{
    int32_t len = (int32_t)sizeof(ws.expansionbuffer);
    _kernel_oserror *err = XOS_BinaryToDecimal(value, (char *)ws.expansionbuffer, &len);
    if (err) {
        return err;
    }
    return output_expansionbuffer(ws, len);
}

_kernel_oserror *output_numberspace(int32_t value, PDriverWS& ws)
{
    int32_t len = (int32_t)sizeof(ws.expansionbuffer);
    _kernel_oserror *err = XOS_BinaryToDecimal(value, (char *)ws.expansionbuffer, &len);
    if (err) {
        return err;
    }
    ws.expansionbuffer[len++] = ' ';
    return output_expansionbuffer(ws, len);
}

_kernel_oserror *output_coordpair(int32_t x, int32_t y, PDriverWS& ws)
{
    _kernel_oserror *err = output_numberspace(x, ws);
    if (err) {
        return err;
    }
    return output_numberspace(y, ws);
}

_kernel_oserror *output_rgbvalue(uint32_t bbGGRR00, PDriverWS& ws)
{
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
_kernel_oserror *output_variable(const char *name, PDriverWS& ws)
{
    int32_t len = sizeof(ws.expansionbuffer);
    int32_t used, context;
    OS::VarType type(OS::VarType_String);
    _kernel_oserror *err = OS::xreadVarVal(name, ws.expansionbuffer, len, 0, type, used, context, type);
    if (err)
        return err;

    return output_stringN(ws.expansionbuffer, len, 32, 126, ws);
}

// buffered byte output
_kernel_oserror *bput(char c, JobWS& jobWS)
{
    SharedOutputState& sharedOutput(jobWS.sharedOutput());
    char *buf = sharedOutput.bputBuffer().m_bytes;
    uint8_t count = sharedOutput.bufferedCount();

    buf[count++] = c;

#if PSFlushAtEOL
    if (c != '\n' && count < 90) {
#else
    if (count < 90) {
#endif
        sharedOutput.setBufferedCount(count);
        return nullptr;
    }

    sharedOutput.reset();

    uint32_t unwritten;
    return OSGBPB::xwrite(jobWS.jobhandle, buf, count, unwritten);
}

_kernel_oserror *bput(char c, PDriverWS& ws)
{
    return bput(c, toJobWS(*ws.currentws));
}

_kernel_oserror *bput_flush(JobWS& jobWS)
{
    SharedOutputState& sharedOutput(jobWS.sharedOutput());
    uint32_t count = sharedOutput.bufferedCount();
    if (count == 0)
        return nullptr;

    char *buf = sharedOutput.bputBuffer().m_bytes;
    sharedOutput.reset();

    uint32_t unwritten;
    return OSGBPB::xwrite(jobWS.jobhandle, buf, count, unwritten);
}

_kernel_oserror *bput_flush(PDriverWS& ws)
{
    return bput_flush(toJobWS(*ws.currentws));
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
