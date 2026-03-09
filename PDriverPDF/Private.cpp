#include "Core/PDriver.h"
#include "Private.h"

#include "JobWS.h"
#include "PDriverPDF.h"

#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include "RLib/OS.h"
#include "RLib/OSGBPB.h"

#include <stddef.h>
#include <string.h>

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

    err = bput('(', ws);
    if (err) {
        return err;
    }

    while (len-- > 0) {
        if (linecount >= 68) {
            err = bput('\\', ws);
            if (err) {
                return err;
            }
            err = bput('\n', ws);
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
            err = bput('\\', ws);
            if (err) {
                return err;
            }
            err = bput((uint8_t)('0' + (ch >> 6)), ws);
            if (err) {
                return err;
            }
            err = bput((uint8_t)('0' + ((ch >> 3) & 0x7)), ws);
            if (err) {
                return err;
            }
            ch = (uint8_t)('0' + (ch & 0x7));
            linecount += 1;
            err = bput(ch, ws);
            if (err) {
                return err;
            }
            continue;
        }

        if (ch == '\\' || ch == '(' || ch == ')') {
            linecount += 1;
            err = bput('\\', ws);
            if (err) {
                return err;
            }
        }

        linecount += 1;
        err = bput(ch, ws);
        if (err) {
            return err;
        }
    }

    err = bput(')', ws);
    if (err) {
        return err;
    }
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
        FontHandle *ptr = (uint32_t *)(uintptr_t)jobWS.currentfontptr;
        FontHandle value = *ptr;
        ptr++;
        *ptr = value;
        jobWS.currentfontptr = ptr;
    }
#endif

    {
        uint32_t *ptr = jobWS.currentcolptr;
        uint32_t value = *ptr;
        ptr++;
        *ptr = value;
        jobWS.currentcolptr = ptr;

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
    _kernel_oserror *err = output_immstring("q\n", ws);
    if (err) {
        return err;
    }
    return output_savecommon(jobWS);
}

_kernel_oserror *output_gsave(JobWS& jobWS,
                             PDriverWS& ws)
{
    _kernel_oserror *err = output_immstring("q\n", ws);
    if (err) {
        return err;
    }
    return output_savecommon(jobWS);
}

static _kernel_oserror *output_restorecommon(JobWS& jobWS)
{
#if PSTextSpeedUps
    {
        FontHandle *ptr = jobWS.currentfontptr;
        ptr--;
        jobWS.currentfontptr = ptr;
    }
#endif

    {
        uint32_t *ptr = jobWS.currentcolptr;
        ptr--;
        jobWS.currentcolptr = ptr;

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
    _kernel_oserror *err = output_immstring("Q\n", ws);
    if (err) {
        return err;
    }
    return output_restorecommon(jobWS);
}

_kernel_oserror *output_grestore(JobWS& jobWS,
                                PDriverWS& ws)
{
    _kernel_oserror *err = output_immstring("Q\n", ws);
    if (err) {
        return err;
    }
    return output_restorecommon(jobWS);
}

_kernel_oserror *output_character(uint8_t ch, PDriverWS& ws)
{
    return bput(ch, ws);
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

_kernel_oserror *output_real(int32_t numerator,
                            int32_t denominator,
                            PDriverWS& ws)
{
    if (denominator == 0)
        return output_number(numerator, ws);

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

    _kernel_oserror *err = nullptr;
    if (sign) {
        err = output_character('-', ws);
        if (err) {
            return err;
        }
    }

    err = output_number(integer, ws);
    if (err) {
        return err;
    }

    if (rem == 0) {
        return nullptr;
    }

    /* 4 decimal places, rounded. */
    int32_t frac = (int32_t)((((int64_t)rem * 10000) + (d / 2)) / d);
    if (frac == 0) {
        return nullptr;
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

    return output_immstring(buf, ws);
}

_kernel_oserror *output_bytes(const uint8_t *data,
                             uint32_t length,
                             PDriverWS& ws)
{
    for (uint32_t i = 0; i < length; ++i) {
        _kernel_oserror *err = bput(data[i], ws);
        if (err) {
            return err;
        }
    }
    return nullptr;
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

    int used, context;
    OS::VarType type;
    _kernel_oserror *err = OS::xreadVarVal(name, ws.expansionbuffer, len,
                                           0, OS::VarType_String,
                                           used, context, type);
    if (err) {
        return err;
    }

    return output_stringN((const char *)ws.expansionbuffer, len, 32, 126, ws);
}

/* buffered byte output */
_kernel_oserror *bput(char ch, JobWS& jobWS)
{
    PdfDocument& pdf(jobWS.m_pdfDocument);
    SharedOutputState& sharedOutput(jobWS.sharedOutput());
    uint8_t count = sharedOutput.bufferedCount();

    pdf.noteOutputByte();

#if PSFlushAtEOL
    if (ch != '\n' && count < 89u) {
        sharedOutput.bputBuffer().m_bytes[count++] = (char)ch;
        sharedOutput.setBufferedCount(count);
        return nullptr;
    }
#else
    if (count < 89u) {
        sharedOutput.bputBuffer().m_bytes[count++] = (char)ch;
        sharedOutput.setBufferedCount(count);
        return nullptr;
    }
#endif

    sharedOutput.bputBuffer().m_bytes[count++] = (char)ch;
    uint32_t length = count;
    sharedOutput.reset();

    uint32_t unwritten;
    return OSGBPB::xwrite(jobWS.jobhandle, sharedOutput.bputBuffer().m_bytes, length, unwritten);
}

_kernel_oserror *bput(char ch, PDriverWS& ws)
{
    return bput(ch, toJobWS(*ws.currentws));
}

_kernel_oserror *bput_flush(JobWS& jobWS)
{
    SharedOutputState& sharedOutput(jobWS.sharedOutput());
    uint32_t length = sharedOutput.bufferedCount();
    if (length == 0)
        return nullptr;

    sharedOutput.reset();

    uint32_t unwritten;
    return OSGBPB::xwrite(jobWS.jobhandle, sharedOutput.bputBuffer().m_bytes, length, unwritten);
}

_kernel_oserror *bput_flush(PDriverWS& ws)
{
    return bput_flush(toJobWS(*ws.currentws));
}

static _kernel_oserror *pdf_begin_obj(JobWS& jobWS,
                                     PDriverWS& pdfWS,
                                     PdfObjectId objectId)
{
    PdfObjectTable& objectTable(jobWS.m_pdfDocument.objectTable());

    _kernel_oserror* err = objectTable.ensureOffsetCapacity(objectId);
    if (err != nullptr)
        return err;

    objectTable.setObjectOffset(objectId, objectTable.fileOffset());

    err = output_number((int32_t)objectId.value(), pdfWS);
    if (err != nullptr)
        return err;

    return output_immstring(" 0 obj\n", pdfWS);
}

static _kernel_oserror *pdf_end_obj(PDriverWS& pdf_ws)
{
    return output_immstring("endobj\n", pdf_ws);
}

static _kernel_oserror *pdf_output_offset10(uint32_t value, PDriverWS& pdf_ws)
{
    char buf[11];
    for (int i = 9; i >= 0; --i) {
        buf[i] = (char)('0' + (value % 10u));
        value /= 10u;
    }
    buf[10] = '\0';
    return output_immstring(buf, pdf_ws);
}

static _kernel_oserror *pdf_output_mp(uint32_t mp_value, PDriverWS& pdf_ws)
{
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

_kernel_oserror *pdf_begin_document(JobWS& jobWS,
                                   PDriverWS& pdf_ws,
                                   const char *title)
{
    PdfDocument& pdf(jobWS.m_pdfDocument);

    (void)title;
    pdf.init();

    return output_immstring("%PDF-1.4\n", pdf_ws);
}

_kernel_oserror *pdf_begin_page(int32_t left,
                               int32_t bottom,
                               int32_t right,
                               int32_t top,
                               JobWS& jobWS,
                               PDriverWS& pdf_ws)
{
    PdfDocument& pdf(jobWS.m_pdfDocument);
    PdfPage& page(pdf.currentPage());
    (void)left;
    (void)bottom;

    _kernel_oserror *err = pdf.createNewPage();
    if (err) {
        return err;
    }

    err = pdf_begin_obj(jobWS, pdf_ws, page.pageObject().objectId());
    if (err) {
        return err;
    }
    err = output_immstring("<< /Type /Page /Parent ", pdf_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)pdf.pagesRootObject().value(), pdf_ws);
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
    err = output_number((int32_t)page.contentsObject().value(), pdf_ws);
    if (err) {
        return err;
    }
    err = output_immstring(" 0 R /Resources ", pdf_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)pdf.resourcesObject().value(), pdf_ws);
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

    err = pdf_begin_obj(jobWS, pdf_ws, page.contentsObject().objectId());
    if (err) {
        return err;
    }
    err = output_immstring("<< /Length ", pdf_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)page.lengthObject().value(), pdf_ws);
    if (err) {
        return err;
    }
    err = output_immstring(" 0 R >>\nstream\n", pdf_ws);
    if (err) {
        return err;
    }

    page.beginStream();

    /* Scale OS units to points: 1/180 inch -> 0.4 pt. */
    err = output_immstring("q\n0.4 0 0 0.4 0 0 cm\n", pdf_ws);
    if (err) {
        return err;
    }
    return nullptr;
}

_kernel_oserror *pdf_end_page(JobWS& jobWS,
                             PDriverWS& pdf_ws)
{
    PdfDocument& pdf(jobWS.m_pdfDocument);
    PdfPage& page(pdf.currentPage());

    if (!page.inPage())
        return nullptr;

    _kernel_oserror *err = output_immstring("Q\n", pdf_ws);
    if (err) {
        return err;
    }

    page.closeStream();
    err = output_immstring("endstream\nendobj\n", pdf_ws);
    if (err) {
        return err;
    }

    err = pdf_begin_obj(jobWS, pdf_ws, page.lengthObject().objectId());
    if (err) {
        return err;
    }
    err = output_number((int32_t)page.streamLength(), pdf_ws);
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

    page.endStream();
    return nullptr;
}

static _kernel_oserror *pdf_output_images(JobWS& jobWS,
                                          PDriverWS& pdf_ws)
{
    PdfDocument& pdf(jobWS.m_pdfDocument);
    PdfImageRecord *rec = pdf.firstImage();
    while (rec) {
        _kernel_oserror *err = pdf_begin_obj(jobWS, pdf_ws, rec->objectId());
        if (err) {
            return err;
        }
        err = output_immstring("<< /Type /XObject /Subtype /Image /Width ", pdf_ws);
        if (err) {
            return err;
        }
        err = output_number((int32_t)rec->width(), pdf_ws);
        if (err) {
            return err;
        }
        err = output_immstring(" /Height ", pdf_ws);
        if (err) {
            return err;
        }
        err = output_number((int32_t)rec->height(), pdf_ws);
        if (err) {
            return err;
        }
        err = output_immstring(" /ColorSpace ", pdf_ws);
        if (err) {
            return err;
        }
        if (rec->colourSpace() == PdfImageColourSpace_Gray) {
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
        err = output_number((int32_t)rec->length(), pdf_ws);
        if (err) {
            return err;
        }
        err = output_immstring(" >>\nstream\n", pdf_ws);
        if (err) {
            return err;
        }
        err = output_bytes(rec->data(), rec->length(), pdf_ws);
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
        rec = rec->next();
    }
    return nullptr;
}

static _kernel_oserror *pdf_output_fonts(JobWS& jobWS,
                                         PDriverWS& pdf_ws)
{
    PdfDocument& pdf(jobWS.m_pdfDocument);
    PdfFontRecord *rec = pdf.firstFont();
    while (rec) {
        _kernel_oserror *err = pdf_begin_obj(jobWS, pdf_ws, rec->objectId());
        if (err) {
            return err;
        }
        err = output_immstring("<< /Type /Font /Subtype /Type1 /BaseFont /", pdf_ws);
        if (err) {
            return err;
        }
        err = output_immstring(rec->name(), pdf_ws);
        if (err) {
            return err;
        }
        if (rec->usesWinAnsiEncoding()) {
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
        rec = rec->next();
    }
    return nullptr;
}

static _kernel_oserror *pdf_output_resources(JobWS& jobWS,
                                            PDriverWS& pdf_ws)
{
    PdfDocument& pdf(jobWS.m_pdfDocument);
    _kernel_oserror *err = pdf_begin_obj(jobWS, pdf_ws,
                                         pdf.resourcesObject().objectId());
    if (err) {
        return err;
    }

    err = output_immstring("<< /ProcSet [/PDF /Text /ImageB /ImageC /ImageI]", pdf_ws);
    if (err) {
        return err;
    }

    PdfFontRecord *font = pdf.firstFont();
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
            err = output_number((int32_t)font->resourceId(), pdf_ws);
            if (err) {
                return err;
            }
            err = output_immstring(" ", pdf_ws);
            if (err) {
                return err;
            }
            err = output_number((int32_t)font->objectId().value(), pdf_ws);
            if (err) {
                return err;
            }
            err = output_immstring(" 0 R", pdf_ws);
            if (err) {
                return err;
            }
            font = font->next();
        }
        err = output_immstring(" >>", pdf_ws);
        if (err) {
            return err;
        }
    }

    PdfImageRecord *rec = pdf.firstImage();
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
            err = output_number((int32_t)rec->objectId().value(), pdf_ws);
            if (err) {
                return err;
            }
            err = output_immstring(" ", pdf_ws);
            if (err) {
                return err;
            }
            err = output_number((int32_t)rec->objectId().value(), pdf_ws);
            if (err) {
                return err;
            }
            err = output_immstring(" 0 R", pdf_ws);
            if (err) {
                return err;
            }
            rec = rec->next();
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

_kernel_oserror *pdf_end_document(JobWS& jobWS,
                                 PDriverWS& pdf_ws)
{
    PdfDocument& pdf(jobWS.m_pdfDocument);
    PdfObjectTable& objectTable(pdf.objectTable());
    PdfPage& page(pdf.currentPage());

    if (page.inPage()) {
        _kernel_oserror *err = pdf_end_page(jobWS, pdf_ws);
        if (err) {
            return err;
        }
    }

    _kernel_oserror *err = pdf_output_images(jobWS, pdf_ws);
    if (err) {
        return err;
    }
    err = pdf_output_fonts(jobWS, pdf_ws);
    if (err) {
        return err;
    }
    err = pdf_output_resources(jobWS, pdf_ws);
    if (err) {
        return err;
    }

    pdf.freeResourceStorage();

    err = pdf_begin_obj(jobWS, pdf_ws, pdf.pagesRootObject().objectId());
    if (err) {
        return err;
    }
    err = output_immstring("<< /Type /Pages /Kids [", pdf_ws);
    if (err) {
        return err;
    }
    for (uint32_t i = 0; i < pdf.pageCount(); ++i) {
        err = output_number((int32_t)pdf.pageAt(i).objectId().value(), pdf_ws);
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
    err = output_number((int32_t)pdf.pageCount(), pdf_ws);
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

    err = pdf_begin_obj(jobWS, pdf_ws, pdf.catalogObject().objectId());
    if (err) {
        return err;
    }
    err = output_immstring("<< /Type /Catalog /Pages ", pdf_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)pdf.pagesRootObject().value(), pdf_ws);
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

    uint32_t xrefStart = objectTable.fileOffset();
    err = output_immstring("xref\n0 ", pdf_ws);
    if (err) {
        return err;
    }
    uint32_t objCount = objectTable.objectCount();
    err = output_number((int32_t)(objCount + 1), pdf_ws);
    if (err) {
        return err;
    }
    err = output_immstring("\n0000000000 65535 f \n", pdf_ws);
    if (err) {
        return err;
    }
    for (uint32_t i = 1; i <= objCount; ++i) {
        err = pdf_output_offset10(objectTable.objectOffset(i), pdf_ws);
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
    err = output_number((int32_t)(objCount + 1), pdf_ws);
    if (err) {
        return err;
    }
    err = output_immstring(" /Root ", pdf_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)pdf.catalogObject().value(), pdf_ws);
    if (err) {
        return err;
    }
    err = output_immstring(" 0 R >>\nstartxref\n", pdf_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)xrefStart, pdf_ws);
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
