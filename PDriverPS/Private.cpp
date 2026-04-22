#include "Core/PDriver.h"

#define PDRIVERPS_PRIVATE_NO_COMPAT_MACROS
#include "Private.h"

#include "GlobalWS.h"
#include "JobWS.h"
#include "Output.h"
#include "PDriverPS.h"

#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <stddef.h>

#if Medusa
extern const uint32_t SpriteType_RISCOS5;
extern const uint32_t SpriteType_New8bpp;
#endif

#if PSDebugEscapes
static MyError readescapestate(int *escaped) {
    MyError err = XOS_ReadEscapeState(escaped);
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

static MyError context_push(JobWS& jobWS)
{
#if DevelopmentChecks
    if (!jobWS.m_context.push())
        return &saveoverflowdisaster;
#else
    jobWS.m_context.push();
#endif

    return nullptr;
}

static MyError context_pop(JobWS& jobWS)
{
#if DevelopmentChecks
    if (!jobWS.m_context.pop())
        return &restoreunderflowdisaster;
#else
    jobWS.m_context.pop();
#endif

    return nullptr;
}

static MyError output_expansionbuffer(PDriverWS& ws,
                                      int32_t len,
                                      Output& output)
{
    return output_stringN((const char*)ws.expansionbuffer, len, 1, 126, output);
}

/* Output a string of printable characters as a PostScript string, taking care:
 *   (a) not to produce lines of more than 72 characters.
 *   (b) to output characters outside the range ASCII 32-126 as octal escape
 *       sequences.
 *   (c) to output "(", ")" and "\\" as escape sequences.
 */
static MyError output_PSstring_dir(const uint8_t* str,
                                   uint32_t len,
                                   int step,
                                   Output& output)
{
    MyError err;
    const uint8_t* p = str;
    if (step < 0 && len != 0) {
        p = str + len - 1;
    }
    uint32_t linecount = 1;

    if ((err = output.write('(')) != nullptr)
        return err;

    while (len-- > 0) {
        if (linecount >= 68) {
            if ((err = output.write('\\')) != nullptr)
                return err;

            if ((err = output.write('\n')) != nullptr)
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
                return ErrorBlock_Escape;
        }

        uint8_t ch = *p;
        p += step;

        if (ch < ' ' || ch >= 126) {
            linecount += 3;

            if ((err = output.write('\\')) != nullptr)
                return err;

            if ((err = output.write((uint8_t)('0' + (ch >> 6)))) != nullptr)
                return err;

            if ((err = output.write((uint8_t)('0' + ((ch >> 3) & 0x7)))) != nullptr)
                return err;

            ch = (uint8_t)('0' + (ch & 0x7));
            linecount += 1;

            if ((err = output.write(ch)) != nullptr)
                return err;

            continue;
        }

        if (ch == '\\' || ch == '(' || ch == ')') {
            linecount += 1;

            if ((err = output.write('\\')) != nullptr)
                return err;
        }

        linecount += 1;

        if ((err = output.write(ch)) != nullptr)
            return err;
    }

    if ((err = output.write(')')) != nullptr)
        return err;

    return output.write('\n');
}

MyError output_PSstringBackwards(const uint8_t* str,
                                 uint32_t len,
                                 Output& output)
{
    return output_PSstring_dir(str, len, -1, output);
}

MyError output_PSstring(const uint8_t* str,
                        uint32_t len,
                        Output& output)
{
    return output_PSstring_dir(str, len, 1, output);
}

/* Ensure that we are using the OS co-ordinate system. */
MyError ensure_OScoords(Output& output,
                        JobWS& jobWS)
{
    if (jobWS.coordsystem != 0) {
        jobWS.coordsystem = 0;
        return output_grestore(output, jobWS);
    }
    return nullptr;
}

/* Ensure that we are using the text co-ordinate system with the correct
 * current font factors.
 */
MyError ensure_textcoords(Output& output,
                          JobWS& jobWS)
{
    int32_t scale_x, scale_y;
    MyError err = XFont_ReadScaleFactor(scale_x, scale_y);
    if (err) {
        return err;
    }

    if (jobWS.coordsystem == 1 &&
        jobWS.coordscaleX == scale_x &&
        jobWS.coordscaleY == scale_y) {
        return nullptr;
    }

    err = ensure_OScoords(output, jobWS);
    if (err) {
        return err;
    }

    jobWS.coordsystem = 1;
    jobWS.coordscaleX = scale_x;
    jobWS.coordscaleY = scale_y;

    err = output_gsave(output, jobWS);
    if (err) {
        return err;
    }

    err = output_coordpair(scale_x, scale_y, output);
    if (err) {
        return err;
    }
    return output.write("TS\n");
}

// Output a "save" and update the (font and) colour control information accordingly.
MyError output_save(Output& output,
                    JobWS& jobWS)
{
    MyError err = output.write("S\n");
    if (err)
        return err;

    return context_push(jobWS);
}

MyError output_gsave(Output& output,
                     JobWS& jobWS)
{
    MyError err = output.write("GS\n");
    if (err)
        return err;

    return context_push(jobWS);
}

MyError output_restore(Output& output,
                       JobWS& jobWS)
{
    MyError err = output.write("R\n");
    if (err) {
        return err;
    }
    return context_pop(jobWS);
}

MyError output_grestore(Output& output,
                        JobWS& jobWS)
{
    MyError err = output.write("GR\n");
    if (err) {
        return err;
    }
    return context_pop(jobWS);
}

MyError output_string(const char* s, uint8_t min, uint8_t max, Output& output)
{
    return output.writeString(s, min, max);
}

// Send the string pointed to by `s` and containing `len` characters to the file
// handle, but only outputting characters between `min` and `max`
// (inclusive).
MyError output_stringN(const char* s, int32_t len, uint8_t min, uint8_t max,
                       Output& output)
{
    const uint8_t range = (uint8_t)(max - min);
    for (int32_t i = 0; i < len; ++i) {
        uint8_t ch = (uint8_t)s[i];
        if ((uint8_t)(ch - min) <= range) {
            MyError err = output.write(ch);
            if (err) {
                return err;
            }
        }
    }
    return nullptr;
}

MyError output_immgstring(const char* s, Output& output)
{
    return output_gstring(s, output);
}

MyError output_gstring(const char* s, Output& output)
{
    PDriverWS& ws(PDriverWS::instance());
    int32_t len = (int32_t)sizeof(ws.expansionbuffer);
    int truncated = 0;
    MyError err = XOS_GSTrans(s, (char*)ws.expansionbuffer, &len, 0, &truncated);
    if (err) {
        return err;
    }
    if (truncated && len > 0) {
        len -= 1;
    }
    return output_expansionbuffer(ws, len, output);
}

MyError output_coordpair(int32_t x, int32_t y, Output& output)
{
    MyError err = output.writeSpace(x);
    if (err)
        return err;

    return output.writeSpace(y);
}

MyError output_coordpair(OS::Millipoint x, OS::Millipoint y, Output& output)
{
    MyError err = output.writeSpace(x);
    if (err)
        return err;

    return output.writeSpace(y);
}

MyError output_coordpair(Point<OS::Unit> value, Output& output)
{
    MyError err = output.writeSpace(value.x);
    if (err)
        return err;

    return output.writeSpace(value.y);
}

MyError output_coordpair(Offset<OS::Unit> value, Output& output)
{
    MyError err = output.writeSpace(value.dx);
    if (err)
        return err;

    return output.writeSpace(value.dy);
}

MyError output_coordpair(Size<OS::Unit> value, Output& output)
{
    MyError err = output.writeSpace(value.width);
    if (err)
        return err;

    return output.writeSpace(value.height);
}

MyError output_coordpair(Point<Draw::Unit> value, Output& output)
{
    MyError err = output.writeSpace(value.x.raw());
    if (err)
        return err;

    return output.writeSpace(value.y.raw());
}

MyError output_rgbvalue(uint32_t bbGGRR00, Output& output)
{
    MyError err = output.writeSpace((int32_t)((bbGGRR00 >> 8) & 0xFF));
    if (err) {
        return err;
    }
    err = output.writeSpace((int32_t)((bbGGRR00 >> 16) & 0xFF));
    if (err) {
        return err;
    }
    return output.writeSpace((int32_t)((bbGGRR00 >> 24) & 0xFF));
}

/* Read the value of a system variable and print it to the output stream.
 * The value must fit in expansionbuffer and will be truncated if it doesn't.
 */
MyError output_variable(const char* name, Output& output)
{
    PDriverWS& ws(PDriverWS::instance());
    int32_t len = sizeof(ws.expansionbuffer);
    int32_t used, context;
    OS::VarType type(OS::VarType_String);
    MyError err = OS::xreadVarVal(name, ws.expansionbuffer, len, 0, type, used, context, type);
    if (err)
        return err;

    return output_stringN(ws.expansionbuffer, used, 32, 126, output);
}

// buffered byte output
MyError bput(char c, PDriverWS& ws)
{
    Output output(toJobWS(*ws.currentJob()));
    return output.write(c);
}

MyError bput_flush(PDriverWS& ws)
{
    Output output(toJobWS(*ws.currentJob()));
    return output.flush();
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
