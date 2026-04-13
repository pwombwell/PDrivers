#include "Core/PDriver.h"
#include "Private.h"

#include "JobWS.h"
#include "Output.h"
#include "PDriverPDF.h"

#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include "RLib/OS.h"

#include <stddef.h>
#include <string.h>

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

static MyError output_expansionbuffer(PDriverWS& ws,
                                              int32_t len) {
    return output_stringN((const char *)ws.expansionbuffer, len, 1, 126, ws);
}

/* Output a string of printable characters as a PostScript string, taking care:
 *   (a) not to produce lines of more than 72 characters.
 *   (b) to output characters outside the range ASCII 32-126 as octal escape
 *       sequences.
 *   (c) to output "(", ")" and "\\" as escape sequences.
 */
static MyError output_PSstring_dir(PDriverWS& ws,
                                           const uint8_t *str,
                                           uint32_t len,
                                           int step) {
    MyError err;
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
            if (err)
                return err;

            if (escaped)
                return ErrorBlock_Escape;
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

MyError output_PSstringBackwards(const uint8_t *str,
                                         uint32_t len,
                                         PDriverWS& ws)
{
    return output_PSstring_dir(ws, str, len, -1);
}

MyError output_PSstring(const uint8_t *str,
                                uint32_t len,
                                PDriverWS& ws)
{
    return output_PSstring_dir(ws, str, len, 1);
}

/* Ensure that we are using the OS co-ordinate system. */
MyError ensure_OScoords(JobWS& jobWS,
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
MyError ensure_textcoords(JobWS& jobWS,
                                  PDriverWS& ws)
{
    int32_t scale_x, scale_y;
    MyError err = XFont_ReadScaleFactor(scale_x, scale_y);
    if (err) {
        return err;
    }

    Output output(ws);

    if (jobWS.coordsystem == 1 &&
        jobWS.coordscaleX == scale_x &&
        jobWS.coordscaleY == scale_y) {
        return nullptr;
    }

    if ((err = ensure_OScoords(jobWS, ws)) != nullptr)
        return err;

    jobWS.coordsystem = 1;
    jobWS.coordscaleX = scale_x;
    jobWS.coordscaleY = scale_y;

    if ((err = output_gsave(jobWS, ws)) != nullptr)
        return err;

    if ((err = output_coordpair(scale_x, scale_y, ws)) != nullptr)
        return err;
    return output.write("TS\n");
}

static MyError output_savecommon(JobWS& jobWS)
{
#if DevelopmentChecks
    if (!jobWS.m_context.push())
        return &saveoverflowdisaster;
#else
    jobWS.m_context.push();
#endif
    return nullptr;
}

MyError output_save(JobWS& jobWS,
                            PDriverWS& ws)
{
    Output output(ws);
    MyError err = output.write("q\n");
    if (err) {
        return err;
    }
    return output_savecommon(jobWS);
}

MyError output_gsave(JobWS& jobWS,
                             PDriverWS& ws)
{
    Output output(ws);
    MyError err = output.write("q\n");
    if (err) {
        return err;
    }
    return output_savecommon(jobWS);
}

static MyError output_restorecommon(JobWS& jobWS)
{
#if DevelopmentChecks
    if (!jobWS.m_context.pop())
        return &restoreunderflowdisaster;
#else
    jobWS.m_context.pop();
#endif
    return nullptr;
}

MyError output_restore(JobWS& jobWS,
                               PDriverWS& ws)
{
    Output output(ws);
    MyError err = output.write("Q\n");
    if (err) {
        return err;
    }
    return output_restorecommon(jobWS);
}

MyError output_grestore(JobWS& jobWS,
                                PDriverWS& ws)
{
    Output output(ws);
    MyError err = output.write("Q\n");
    if (err) {
        return err;
    }
    return output_restorecommon(jobWS);
}

MyError output_stringN(const char *s, int32_t len, uint8_t min, uint8_t max,
                               PDriverWS& ws)
{
    const uint8_t range = (uint8_t)(max - min);
    for (int32_t i = 0; i < len; ++i) {
        uint8_t ch = (uint8_t)s[i];
        if ((uint8_t)(ch - min) <= range) {
            MyError err = bput(ch, ws);
            if (err) {
                return err;
            }
        }
    }
    return nullptr;
}

MyError output_immgstring(const char *s, PDriverWS& ws)
{
    return output_gstring(s, ws);
}

MyError output_gstring(const char *s, PDriverWS& ws)
{
    int32_t len = (int32_t)sizeof(ws.expansionbuffer);
    int truncated = 0;
    MyError err = XOS_GSTrans(s, (char *)ws.expansionbuffer, &len, 0, &truncated);
    if (err) {
        return err;
    }
    if (truncated && len > 0) {
        len -= 1;
    }
    return output_expansionbuffer(ws, len);
}

MyError output_hexbyte(uint8_t value, PDriverWS& ws)
{
    static const char hexdigits[] = "0123456789ABCDEF";
    MyError err = bput((uint8_t)hexdigits[(value >> 4) & 0xF], ws);
    if (err) {
        return err;
    }
    return bput((uint8_t)hexdigits[value & 0xF], ws);
}


MyError output_real(int32_t numerator, int32_t denominator, PDriverWS& ws)
{
    Output output(ws);

    if (denominator == 0)
        return output.write(numerator);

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

    MyError err = nullptr;
    if (sign) {
        err = output.write('-');
        if (err) {
            return err;
        }
    }

    err = output.write(integer);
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

    return output.write(buf);
}

MyError output_bytes(const uint8_t *data,
                             uint32_t length,
                             PDriverWS& ws)
{
    for (uint32_t i = 0; i < length; ++i) {
        MyError err = bput(data[i], ws);
        if (err) {
            return err;
        }
    }
    return nullptr;
}

MyError output_coordpair(int32_t x, int32_t y, PDriverWS& ws)
{
    MyError err = output_numberspace(x, ws);
    if (err) {
        return err;
    }
    return output_numberspace(y, ws);
}

MyError output_rgbvalue(uint32_t bbGGRR00, PDriverWS& ws)
{
    MyError err = output_numberspace((int32_t)((bbGGRR00 >> 8) & 0xFF), ws);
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
MyError output_variable(const char *name, PDriverWS& ws)
{
    int32_t len = sizeof(ws.expansionbuffer);

    int used, context;
    OS::VarType type;
    MyError err = OS::xreadVarVal(name, ws.expansionbuffer, len,
                                           0, OS::VarType_String,
                                           used, context, type);
    if (err) {
        return err;
    }

    return output_stringN((const char *)ws.expansionbuffer, len, 32, 126, ws);
}

/* buffered byte output */
MyError bput(char ch, PDriverWS& ws)
{
    Output output(ws);
    return output.write(ch);
}

MyError bput_flush(PDriverWS& ws)
{
    Output output(ws);
    return output.flush();
}

static MyError pdf_file_position(JobWS& jobWS, uint32_t& position)
{
    Output output(jobWS);
    return output.filePosition(position);
}

static MyError pdf_begin_obj(JobWS& jobWS,
                                     PDriverWS& pdfWS,
                                     PDF::ObjectId objectId)
{
    PDF::ObjectTable& objectTable(jobWS.m_pdfDocument.objectTable());

    MyError err = objectTable.ensureOffsetCapacity(objectId);
    if (err != nullptr)
        return err;

    uint32_t fileOffset = 0;
    err = pdf_file_position(jobWS, fileOffset);
    if (err) {
        return err;
    }
    objectTable.setObjectOffset(objectId, fileOffset);

    Output output(pdfWS);

    err = output.write((int32_t)objectId.value());
    if (err != nullptr)
        return err;

    return output.write(" 0 obj\n");
}

static MyError pdf_end_obj(PDriverWS& ws)
{
    Output output(ws);

    return output.write("endobj\n");
}

static MyError pdf_output_offset10(uint32_t value, PDriverWS& pdf_ws)
{
    Output output(pdf_ws);

    char buf[11];
    for (int i = 9; i >= 0; --i) {
        buf[i] = (char)('0' + (value % 10u));
        value /= 10u;
    }
    buf[10] = '\0';
    return output.write(buf);
}

static MyError pdf_output_mp(uint32_t mp_value, PDriverWS& pdf_ws)
{
    uint32_t points = mp_value / 1000u;
    uint32_t rem = mp_value % 1000u;
    Output output(pdf_ws);

    MyError err = output.write((int32_t)points);
    if (err) {
        return err;
    }
    err = output.write('.');
    if (err) {
        return err;
    }

    char buf[4];
    buf[0] = (char)('0' + (rem / 100u));
    buf[1] = (char)('0' + ((rem / 10u) % 10u));
    buf[2] = (char)('0' + (rem % 10u));
    buf[3] = '\0';
    return output.write(buf);
}

MyError pdf_begin_document(JobWS& job, const char *title)
{
    PDF::Document& pdf(job.m_pdfDocument);
    Output output(job);

    (void)title;
    pdf.init();

    uint32_t fileOffset = 0;
    MyError err = pdf_file_position(job, fileOffset);
    if (err) {
        return err;
    }

    return output.write("%PDF-1.4\n");
}

MyError pdf_begin_page(int32_t left,
                               int32_t bottom,
                               int32_t right,
                               int32_t top,
                               JobWS& jobWS,
                               PDriverWS& pdf_ws)
{
    PDF::Document& pdf(jobWS.m_pdfDocument);
    PDF::Page& page(pdf.currentPage());
    (void)left;
    (void)bottom;

    Output output(pdf_ws);

    MyError err;
    if ((err = pdf.createNewPage()) != nullptr)
        return err;

    if ((err = pdf_begin_obj(jobWS, pdf_ws, page.pageObject().objectId())) != nullptr)
        return err;
    if ((err = output.write("<< /Type /Page /Parent ")) != nullptr)
        return err;
    if ((err = output.write(pdf.pagesRootObject().value())) != nullptr)
        return err;
    if ((err = output.write(" 0 R /MediaBox [0 0 ")) != nullptr)
        return err;
    if ((err = pdf_output_mp((uint32_t)right, pdf_ws)) != nullptr)
        return err;
    if ((err = output.write(' ')) != nullptr)
        return err;
    if ((err = pdf_output_mp((uint32_t)top, pdf_ws)) != nullptr)
        return err;
    if ((err = output.write("] /Contents ")) != nullptr)
        return err;
    if ((err = output.write((int32_t)page.contentsObject().value())) != nullptr)
        return err;
    if ((err = output.write(" 0 R /Resources ")) != nullptr)
        return err;
    if ((err = output.write((int32_t)pdf.resourcesObject().value())) != nullptr)
        return err;
    if ((err = output.write(" 0 R >>\n")) != nullptr)
        return err;
    if ((err = pdf_end_obj(pdf_ws)) != nullptr)
        return err;

    if ((err = pdf_begin_obj(jobWS, pdf_ws, page.contentsObject().objectId())) != nullptr)
        return err;
    if ((err = output.write("<< /Length ")) != nullptr)
        return err;
    if ((err = output.write((int32_t)page.lengthObject().value())) != nullptr)
        return err;
    if ((err = output.write(" 0 R >>\nstream\n")) != nullptr)
        return err;

    uint32_t streamStart = 0;
    if ((err = pdf_file_position(jobWS, streamStart)) != nullptr)
        return err;

    page.beginStream(streamStart);

    /* Scale OS units to points: 1/180 inch -> 0.4 pt. */
    if ((err = output.write("q\n0.4 0 0 0.4 0 0 cm\n")) != nullptr)
        return err;
    return nullptr;
}

MyError pdf_end_page(JobWS& jobWS,
                             PDriverWS& pdf_ws)
{
    PDF::Document& pdf(jobWS.m_pdfDocument);
    PDF::Page& page(pdf.currentPage());

    Output output(pdf_ws);

    if (!page.inPage())
        return nullptr;

    MyError err;
    if ((err = output.write("Q\n")) != nullptr)
        return err;

    uint32_t streamEnd = 0;
    if ((err = pdf_file_position(jobWS, streamEnd)) != nullptr)
        return err;

    page.closeStream(streamEnd);
    if ((err = output.write("endstream\nendobj\n")) != nullptr)
        return err;

    if ((err = pdf_begin_obj(jobWS, pdf_ws, page.lengthObject().objectId())) != nullptr)
        return err;
    if ((err = output.write((int32_t)page.streamLength())) != nullptr)
        return err;
    if ((err = output.write("\n")) != nullptr)
        return err;
    if ((err = pdf_end_obj(pdf_ws)) != nullptr)
        return err;

    page.endStream();
    return nullptr;
}

static MyError pdf_output_images(JobWS& jobWS,
                                          PDriverWS& pdf_ws)
{
    PDF::Document& pdf(jobWS.m_pdfDocument);
    PDF::ImageRecord* rec = pdf.firstImage();
    Output output(pdf_ws);

    while (rec) {
        MyError err;
        if ((err = pdf_begin_obj(jobWS, pdf_ws, rec->objectId())) != nullptr)
            return err;
        if ((err = output.write("<< /Type /XObject /Subtype /Image /Width ")) != nullptr)
            return err;
        if ((err = output.write((int32_t)rec->width())) != nullptr)
            return err;
        if ((err = output.write(" /Height ")) != nullptr)
            return err;
        if ((err = output.write((int32_t)rec->height())) != nullptr)
            return err;
        if ((err = output.write(" /ColorSpace ")) != nullptr)
            return err;
        if (rec->colourSpace() == PDF::ImageColourSpace_Gray) {
            err = output.write("/DeviceGray");
        } else {
            err = output.write("/DeviceRGB");
        }
        if (err) {
            return err;
        }
        if ((err = output.write(" /BitsPerComponent 8 /Filter /DCTDecode /Length ")) != nullptr)
            return err;
        if ((err = output.write((int32_t)rec->length())) != nullptr)
            return err;
        if ((err = output.write(" >>\nstream\n")) != nullptr)
            return err;
        if ((err = output_bytes(rec->data(), rec->length(), pdf_ws)) != nullptr)
            return err;
        if ((err = output.write("\nendstream\n")) != nullptr)
            return err;
        if ((err = pdf_end_obj(pdf_ws)) != nullptr)
            return err;
        rec = rec->next();
    }
    return nullptr;
}

static MyError pdf_output_fonts(JobWS& jobWS,
                                         PDriverWS& pdf_ws)
{
    PDF::Document& pdf(jobWS.m_pdfDocument);
    PDF::FontRecord* rec = pdf.firstFont();
    Output output(pdf_ws);

    while (rec) {
        MyError err = pdf_begin_obj(jobWS, pdf_ws, rec->objectId());
        if (err) {
            return err;
        }
        err = output.write("<< /Type /Font /Subtype /Type1 /BaseFont /");
        if (err) {
            return err;
        }
        err = output.write(rec->name());
        if (err) {
            return err;
        }
        if (rec->usesWinAnsiEncoding()) {
            err = output.write(" /Encoding /WinAnsiEncoding");
            if (err) {
                return err;
            }
        }
        err = output.write(" >>\n");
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

static MyError pdf_output_resources(JobWS& jobWS,
                                            PDriverWS& pdf_ws)
{
    PDF::Document& pdf(jobWS.m_pdfDocument);
    Output output(pdf_ws);

    MyError err;
    if ((err = pdf_begin_obj(jobWS, pdf_ws, pdf.resourcesObject().objectId())) != nullptr)
        return err;

    if ((err = output.write("<< /ProcSet [/PDF /Text /ImageB /ImageC /ImageI]")) != nullptr)
        return err;

    PDF::FontRecord* font = pdf.firstFont();
    if (font) {
        if ((err = output.write(" /Font <<")) != nullptr)
            return err;
        while (font) {
            if ((err = output.write(" /F")) != nullptr)
                return err;
            if ((err = output.write((int32_t)font->resourceId())) != nullptr)
                return err;
            if ((err = output.write(" ")) != nullptr)
                return err;
            if ((err = output.write((int32_t)font->objectId().value())) != nullptr)
                return err;
            if ((err = output.write(" 0 R")) != nullptr)
                return err;
            font = font->next();
        }
        if ((err = output.write(" >>")) != nullptr)
            return err;
    }

    PDF::ImageRecord* rec = pdf.firstImage();
    if (rec) {
        if ((err = output.write(" /XObject <<")) != nullptr)
            return err;
        while (rec) {
            if ((err = output.write(" /Im")) != nullptr)
                return err;
            if ((err = output.write(rec->objectId().value())) != nullptr)
                return err;
            if ((err = output.write(" ")) != nullptr)
                return err;
            if ((err = output.write(rec->objectId().value())) != nullptr)
                return err;
            if ((err = output.write(" 0 R")) != nullptr)
                return err;
            rec = rec->next();
        }
        if ((err = output.write(" >>")) != nullptr)
            return err;
    }

    if ((err = output.write(" >>\n")) != nullptr)
        return err;
    return pdf_end_obj(pdf_ws);
}

MyError pdf_end_document(JobWS& jobWS,
                                 PDriverWS& pdf_ws)
{
    PDF::Document& pdf(jobWS.m_pdfDocument);
    PDF::ObjectTable& objectTable(pdf.objectTable());
    PDF::Page& page(pdf.currentPage());

    if (page.inPage()) {
        MyError err = pdf_end_page(jobWS, pdf_ws);
        if (err) {
            return err;
        }
    }

    Output output(jobWS);

    MyError err = pdf_output_images(jobWS, pdf_ws);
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
    err = output.write("<< /Type /Pages /Kids [");
    if (err) {
        return err;
    }
    for (uint32_t i = 0; i < pdf.pageCount(); ++i) {
        err = output.write((int32_t)pdf.pageAt(i).objectId().value());
        if (err) {
            return err;
        }
        if ((err = output.write(" 0 R ")) != nullptr)
            return err;
    }
    if ((err = output.write("] /Count ")) != nullptr)
        return err;
    err = output.write((int32_t)pdf.pageCount());
    if (err) {
        return err;
    }
    if ((err = output.write(" >>\n")) != nullptr)
        return err;
    err = pdf_end_obj(pdf_ws);
    if (err) {
        return err;
    }

    err = pdf_begin_obj(jobWS, pdf_ws, pdf.catalogObject().objectId());
    if (err) {
        return err;
    }
    if ((err = output.write("<< /Type /Catalog /Pages ")) != nullptr)
        return err;
    if ((err = output.write((int32_t)pdf.pagesRootObject().value())) != nullptr)
        return err;
    if ((err = output.write(" 0 R >>\n")) != nullptr)
        return err;
    if ((err = pdf_end_obj(pdf_ws)) != nullptr)
        return err;

    uint32_t xrefStart = 0;
    if ((err = pdf_file_position(jobWS, xrefStart)) != nullptr)
        return err;
    if ((err = output.write("xref\n0 ")) != nullptr)
        return err;
    uint32_t objCount = objectTable.objectCount();
    if ((err = output.write((int32_t)(objCount + 1))) != nullptr)
        return err;
    if ((err = output.write("\n0000000000 65535 f \n")) != nullptr)
        return err;
    for (uint32_t i = 1; i <= objCount; ++i) {
        if ((err = pdf_output_offset10(objectTable.objectOffset(i), pdf_ws)) != nullptr)
            return err;
        if ((err = output.write(" 00000 n \n")) != nullptr)
            return err;
    }

    if ((err = output.write("trailer\n<< /Size ")) != nullptr)
        return err;
    if ((err = output.write((int32_t)(objCount + 1))) != nullptr)
        return err;
    if ((err = output.write(" /Root ")) != nullptr)
        return err;
    if ((err = output.write((int32_t)pdf.catalogObject().value())) != nullptr)
        return err;
    if ((err = output.write(" 0 R >>\nstartxref\n")) != nullptr)
        return err;
    if ((err = output.write((int32_t)xrefStart)) != nullptr)
        return err;
    if ((err = output.write("\n%%EOF\n")) != nullptr)
        return err;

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
