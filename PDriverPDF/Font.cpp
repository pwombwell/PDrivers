#include "Core/PDriver.h"

#include "Colour.h"
#include "GlobalWS.h"
#include "JobWS.h"
#include "Output.h"
#include "PDriverPDF.h"
#include "Private.h"

#include "Common/PrinterFontName.h"
#include "Core/Colour.h"
#include "Core/Constants.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Keep legacy PS logic excluded while PDF-native text path is enabled. */
#define PDF_FONT_STUB 1

/* Transitional overloads while migrating backend entry points to workspace-last. */
MyError font_restorecolours(int32_t handle, CoreWS& ws);


#if BeingDeveloped
static const char forcekerns_name[] = "PDriver$PSForceKerning";
#endif

static MyError font_output_realspace(int32_t numerator,
                                             int32_t denominator,
                                     Output& output)
{
    MyError err = output.writeReal(numerator, denominator);
    if (err) {
        return err;
    }
    return output.write(' ');
}

static MyError font_output_text_matrix(const Draw::Matrix& matrix,
                                               int32_t tx,
                                               int32_t ty,
                                            PDriverWS& psWS)
{
    MyError err;

    Output output(psWS);
    
    if ((err = font_output_realspace(matrix.a.raw(), 65536, output)) != nullptr)
        return err;
    if ((err = font_output_realspace(matrix.b.raw(), 65536, output)) != nullptr)
        return err;
    if ((err = font_output_realspace(matrix.c.raw(), 65536, output)) != nullptr)
        return err;
    if ((err = font_output_realspace(matrix.d.raw(), 65536, output)) != nullptr)
        return err;
    if ((err = output.writeSpace(tx)) != nullptr)
        return err;
    if ((err = output.writeSpace(ty)) != nullptr)
        return err;
    return output.write("Tm\n");
}


static const char *font_makepsfont_resolve_name(const char *name,
                                                uint32_t paint_flags,
                                                char *buffer,
                                                uint32_t buffer_size) {
    if (name == nullptr || buffer == nullptr || buffer_size == 0u) {
        return name;
    }

    memset(buffer, 0, buffer_size);

    uint32_t flags = 0u;
    /* Use transient naming path (RO_/RK_) and RF/RFE remap semantics. */
    flags |= (1u << 2) | (1u << 4);
    if ((paint_flags & FontPaintFlag_Kern) != 0u) {
        flags |= (1u << 3);
    }

    MyError err = XMakePSFont_MakeFont(MakePSFont::OutputHandle_NameOnly,
                                               name,
                                               buffer,
                                               &buffer_size,
                                               flags);
    if (err != nullptr || buffer[0] == '\0') {
        return name;
    }
    return buffer;
}

static MyError font_output_identity_text_matrix(int32_t tx,
                                                        int32_t ty,
                                                    PDriverWS& psWS)
{
    Output output(psWS);

    MyError err;
    if ((err = output.write("1 0 0 1 ")) != nullptr)
        return err;
    if ((err = output.writeSpace(tx)) != nullptr)
        return err;
    if ((err = output.writeSpace(ty)) != nullptr)
        return err;
    return output.write("Tm\n");
}

static MyError font_output_pdf_charliteral(uint8_t c,
                                                   PDriverWS& psWS)
{
    Output output(psWS);

    MyError err;
    if ((err = output.write('(')) != nullptr)
        return err;

    if (c < ' ' || c >= 126) {
        if ((err = output.write('\\')) != nullptr)
            return err;
        if ((err = output.write('0' + (c >> 6))) != nullptr)
            return err;
        if ((err = output.write('0' + ((c >> 3) & 0x7))) != nullptr)
            return err;
        if ((err = output.write('0' + (c & 0x7))) != nullptr)
            return err;
    } else {
        if (c == '\\' || c == '(' || c == ')') {
            if ((err = output.write('\\')) != nullptr)
                return err;
        }
        if ((err = output.write(c)) != nullptr)
            return err;
    }

    return output.write(')');
}

static PrinterFontResolution font_resolve_printer_name(FontHandle fontHandle,
                                                       JobWS& jobWS,
                                                       PDriverWS& psWS)
{
    FontBlockEnumerationRecord* enumRecord =
        (FontBlockEnumerationRecord*)psWS.globaltempws.fontPlotting.enumeration_buf;

    return PrinterFontName::resolveForHandle(fontHandle,
                                             psWS.expansionbuffer,
                                             jobWS.jobverbose != 0,
                                             jobWS.fontMapping(),
                                             *enumRecord,
                                             FontBlockWord(PDriverMiscOp_PS_Font),
                                             FontBlockWord(PDriverMiscOp_PS_DF));
}

static uint32_t font_codeunit_bytes(uint32_t flags) {
#if UCSText
    uint32_t width = flags & (FontPaintFlag_16bit | FontPaintFlag_32bit);
    if (width == FontPaintFlag_32bit) {
        return 4u;
    }
    if (width == FontPaintFlag_16bit) {
        return 2u;
    }
#else
    (void)flags;
#endif
    return 1u;
}

static MyError font_output_glyph_tj(const uint8_t *glyph,
                                            uint32_t glyph_len,
                                        PDriverWS& psWS)
{
    Output output(psWS);

    if (glyph_len == 1u) {
        MyError err = font_output_pdf_charliteral(glyph[0], psWS);
        if (err) {
            return err;
        }
        return output.write(" Tj\n");
    }

    MyError err = output_PSstring(glyph, glyph_len, psWS);
    if (err) {
        return err;
    }
    return output.write("Tj\n");
}

static MyError font_make_reversed_units(const uint8_t *chunk,
                                                uint32_t length,
                                                uint32_t unit_bytes,
                                                uint8_t **reversed_out) {
    *reversed_out = nullptr;
    if (chunk == nullptr || length == 0u) {
        return nullptr;
    }

    void *block;
    MyError err = rma_claim(length, block);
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
    return nullptr;
}

static MyError font_scanstring_prefix(uint32_t font_handle,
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
    scan_flags &= (FontPaintFlag_Kern | FontPaintFlag_Matrix |
                   FontPaintFlag_16bit | FontPaintFlag_32bit);
#else
    scan_flags &= (FontPaintFlag_Kern | FontPaintFlag_Matrix);
#endif
    scan_flags &= ~FontPaintFlag_Reversed;
    scan_flags |= (FontPaintFlag_CoordsBlk | FontPaintFlag_UseHandle | FontPaintFlag_Length);

    int32_t coord_block[5];
    coord_block[0] = spaceaddX;
    coord_block[1] = spaceaddY;
    coord_block[2] = charaddX;
    coord_block[3] = charaddY;
    coord_block[4] = -1;

    int32_t scan_x = BigNum;
    int32_t scan_y = BigNum;
    MyError err = XFont_ScanString((int32_t)font_handle, text, scan_flags,
                                           &scan_x, &scan_y, coord_block,
                                           length, nullptr);
    if (err) {
        return err;
    }

    *x_out = scan_x;
    *y_out = scan_y;
    return nullptr;
}

static MyError font_draw_underline(uint32_t flags,
                                           int32_t start_x,
                                           int32_t start_y,
                                           int32_t end_x,
                                           int32_t end_y,
                                           int32_t ulpos_signed,
                                           int32_t ulthick,
                                        CoreWS& ws,
                                           JobWS& jobWS,
                                           PDriverWS& psWS)
{
    const FontPaintState& fontPaint = ws.fontPaint();
    if (ulthick == 0) {
        return nullptr;
    }

    int32_t sx = start_x;
    int32_t sy = start_y;
    int32_t ex = end_x;
    int32_t ey = end_y;

    if ((flags & FontPaintFlag_Matrix) != 0u) {
        const Draw::Matrix& m = fontPaint.m_matrix;
        int32_t offx = (int32_t)(((int64_t)m.c.raw() * ulpos_signed) >> 16);
        int32_t offy = (int32_t)(((int64_t)m.d.raw() * ulpos_signed) >> 16);
        sx += offx;
        sy += offy;
        ex += offx;
        ey += offy;
    } else {
        sy += ulpos_signed;
        ey += ulpos_signed;
    }

    if (sx == ex && sy == ey) {
        return nullptr;
    }

    int32_t line_width = (ulthick < 0) ? -ulthick : ulthick;
    if (line_width == 0) {
        return nullptr;
    }

    MyError err = output_save(jobWS, psWS);
    if (err) {
        return err;
    }

    Output output(psWS);

    if ((err = output.writeSpace(line_width)) != nullptr)
        return err;
    if ((err = output.write("w\n")) != nullptr)
        return err;

    if ((err = output.writeSpace(sx)) != nullptr)
        return err;
    if ((err = output.writeSpace(sy)) != nullptr)
        return err;
    if ((err = output.write("m\n")) != nullptr)
        return err;

    if ((err = output.writeSpace(ex)) != nullptr)
        return err;
    if ((err = output.writeSpace(ey)) != nullptr)
        return err;
    if ((err = output.write("l\nS\n")) != nullptr)
        return err;

    return output_restore(jobWS, psWS);
}

/* Routines to get the correct RGB value for the foreground/background font colours. */
static uint32_t font_getfgrgb(const CoreJobWS *core_job_ws,
                              const JobWS& jobWS)
{
    const FontColourState& colours(jobWS.fontColours().current());
    if (!colours.foregroundUsesGcol()) {
        return colours.foregroundRgb();
    }

    uint32_t gcol = colours.foregroundGcolWithOffset();
    return gcol_lookup(gcol << 8, *core_job_ws);
}

static uint32_t font_getbgrgb(const CoreJobWS *core_job_ws,
                              const JobWS& jobWS)
{
    const FontColourState& colours(jobWS.fontColours().current());
    if (!colours.backgroundUsesGcol()) {
        return colours.backgroundRgb();
    }

    uint32_t gcol = colours.backgroundGcol();
    return gcol_lookup(gcol << 8, *core_job_ws);
}

/* Subroutine to print a chunk of rubout box. */
static MyError font_dorubout(uint32_t bbGGRR00,
                                    int32_t left,
                                    int32_t right,
                                CoreWS& ws)
{
    const FontPaintState& fontPaint = ws.fontPaint();
    int32_t box_left = fontPaint.m_ruboutBox.x0.raw();
    int32_t box_bottom = fontPaint.m_ruboutBox.y0.raw();
    int32_t box_right = fontPaint.m_ruboutBox.x1.raw();
    int32_t box_top = fontPaint.m_ruboutBox.y1.raw();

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

    MyError err = colour_setrealrgb(bbGGRR00, ws);
    if (err) {
        return err;
    }
#if PSCoordSpeedUps
    err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif

    JobWS& jobWS = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;

    err = ensure_OScoords(jobWS, psWS);
    if (err) {
        return err;
    }

    int32_t width = right - left;
    int32_t height = box_top - box_bottom;
    if (width <= 0 || height <= 0)
        return nullptr;

    Output output(psWS);

    err = output.writeSpace(left);
    if (err) {
        return err;
    }
    err = output.writeSpace(box_bottom);
    if (err) {
        return err;
    }
    err = output.writeSpace(width);
    if (err) {
        return err;
    }
    err = output.writeSpace(height);
    if (err) {
        return err;
    }
    return output.write("re\nf\n");
}

static void invalidate_fontstack(FontHandle font,
                                 JobWS& jobWS,
                                 PDriverWS& psWS)
{
#if PSTextSpeedUps
    jobWS.m_context.invalidate(font);
#else
    FontHandle* current = (FontHandle*)&psWS.globaltempws.fontPlotting.currentPSfont;
    if (*current == font) {
        *current = 0xffffffffu;
    }
#endif
}

/* Printer specific code for SWI PDriver_DeclareFont. */
MyError font_declare(const char *name,
                             uint32_t flags,
                             CoreWS& ws)
{
#if PDF_FONT_STUB
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();

    if (name == nullptr) {
        return nullptr;
    }

    size_t count = 0;
    while ((unsigned char)name[count] > ' ') {
        count++;
    }
    count++;

    size_t size = count + 8;
    void *block = nullptr;
    MyError err = rma_claim(size, block);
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

    DeclaredFont *node = (DeclaredFont *)block;
    jobWS.declaredfonts.addHead(node);
    return nullptr;
#else
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    (void)psWS;

#if BeingDeveloped
    int32_t len = -1;
    MyError dev_err = OS::readVarVal(forcekerns_name, nullptr, &len, 0);
    if (!dev_err && len != 0) {
        flags |= 2u;
    }
#endif

    if (name == nullptr) {
        if (jobWS.declaredfonts.head() == nullptr)
            jobWS.declaredfonts.empty();
#if PSDebugFont
        MyError err = output.write("% End of declared fonts\n");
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
    void *block;
    MyError err = rma_claim(size, block);
    if (err) {
        return err;
    }

#if PSDebugFont
    err = output.write("% Declare font '");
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
        err = output.write((uint8_t)ch);
        if (err) {
            return err;
        }
#endif
        idx++;
    }

#if PSDebugFont
    err = output.write("'\n");
    if (err) {
        return err;
    }
#endif

    DeclaredFont *node = (DeclaredFont *)block;
    jobWS.declaredfonts.addHead(node);
    return nullptr;
#endif
}

/* Invalidate any references to the font handle in the font stack. */
MyError font_losefont(FontHandle font,
                               CoreWS& ws)
{
    PDriverWS& psWS = (PDriverWS&)ws;

#if PDF_FONT_STUB
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    if (font == 0) {
        font_fontslost(ws);
        return nullptr;
    }

    invalidate_fontstack(font, jobWS, psWS);
    jobWS.clearMappedFont(font);
    return nullptr;
#else
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    if (font == 0) {
        font_fontslost(ws);
        return nullptr;
    }

    invalidate_fontstack(font, jobWS, &psWS);
    jobWS.clearMappedFont(font);
    return nullptr;
#endif
}

void font_fontslost(CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = (PDriverWS&)ws;

    for (int32_t idx = 255; idx >= 0; --idx) {
        invalidate_fontstack((FontHandle)idx, jobWS, psWS);
    }
    jobWS.clearMappedFonts();
}

/* The string initialisation routine. */
MyError font_stringstart(uint32_t *max_chars_minus1,
                                 uint32_t *passes,
                                CoreWS& ws)
{
    const FontPaintState& fontPaint = ws.fontPaint();
#if PDF_FONT_STUB
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = (PDriverWS&)ws;
    if (max_chars_minus1) {
        *max_chars_minus1 = 0xFF00u;
    }
    if (passes) {
        uint32_t passcount = fontPaint.m_initialFlags & FontPaintFlag_Rubout;
        if (passcount == 0) {
            passcount = 1;
        }
        *passes = passcount;
    }

#if PSTextSpeedUps
    jobWS.m_context.current().m_font = 0xffffffffu;
#endif
    return ensure_OScoords(jobWS, psWS);
#else
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    MyError err = nullptr;
#if PSDebugFont
    err = output.write("% font_stringstart\n");
    if (err) {
        return err;
    }
#endif

    if (max_chars_minus1) {
        *max_chars_minus1 = 0xFF00u;
    }

#if PSCoordSpeedUps
    uint32_t passcount = fontPaint.m_initialFlags & FontPaintFlag_Rubout;
    if (passcount == 0) {
        passcount = 1;
    }
    if (passes) {
        *passes = passcount;
    }

    return ensure_textcoords(jobWS, psWS);
#else
    uint32_t passcount = fontPaint.m_flags & FontPaintFlag_Rubout;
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
    return output.write("TS\n");
#endif
#endif
}

/* The string finalisation routine. */
MyError font_stringend(CoreWS& ws)
{
#if PDF_FONT_STUB
    (void)ws;
    return nullptr;
#else
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSCoordSpeedUps
#if PSDebugFont
    MyError err = output.write("% font_stringend\n");
    if (err) {
        return err;
    }
#endif
    (void)jobWS;
    return nullptr;
#else
#if PSDebugFont
    MyError err = output.write("% font_stringend\n");
    if (err) {
        return err;
    }
#endif
    return output_grestore(jobWS, psWS);
#endif
#endif
}

/* The pass initialisation routine. */
MyError font_passstart(uint32_t pass,
                               CoreWS& ws)
{
    const FontPaintState& fontPaint = ws.fontPaint();
    FontHandle handle = fontPaint.m_font;
#if PDF_FONT_STUB
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;

#if !PSTextSpeedUps
    if (pass == 1) {
        uint32_t *current = &psWS.globaltempws.fontPlotting.currentPSfont;
        *current = 0xFFFFFFFFu;
    }
#endif

    MyError err = font_restorecolours(handle, ws);
    if (err) {
        return err;
    }
    if (pass == 1) {
        return nullptr;
    }

    uint32_t rgb = font_getbgrgb(core_job_ws, jobWS);
    uint32_t *pending = &psWS.globaltempws.fontPlotting.pendingrubout_rgb;
    pending[0] = rgb;
    pending[1] = (uint32_t)fontPaint.m_ruboutBox.x0.raw();
    return nullptr;
#else
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    MyError err = nullptr;
#if PSDebugFont
    err = output.write("% font_passstart\n");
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

    err = font_restorecolours(handle, ws);
    if (err) {
        return err;
    }
    if (pass == 1) {
        return nullptr;
    }

    uint32_t rgb = font_getbgrgb(core_job_ws, jobWS);
    uint32_t *pending = &psWS.globaltempws.fontPlotting.pendingrubout_rgb;
    pending[0] = rgb;
    pending[1] = (uint32_t)fontPaint.m_ruboutBox.x0.raw();
    return nullptr;
#endif
}

/* The pass finalisation routine. */
MyError font_passend(uint32_t pass,
                             CoreWS& ws)
{
    const FontPaintState& fontPaint = ws.fontPaint();
#if PDF_FONT_STUB
    if (pass != 2) {
        return nullptr;
    }

    PDriverWS& psWS = *(PDriverWS *)&ws;

    uint32_t *pending = &psWS.globaltempws.fontPlotting.pendingrubout_rgb;
    uint32_t rgb = pending[0];
    int32_t left = (int32_t)pending[1];
    int32_t right = fontPaint.m_ruboutBox.x1.raw();

    return font_dorubout(rgb, left, right, ws);
#else
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    if (pass != 2) {
        return nullptr;
    }

#if PSDebugFont
    MyError err = output.write("% font_passend\n");
    if (err) {
        return err;
    }
#endif

    uint32_t *pending = &psWS.globaltempws.fontPlotting.pendingrubout_rgb;
    uint32_t rgb = pending[0];
    int32_t left = (int32_t)pending[1];
    int32_t right = fontPaint.m_ruboutBox.x1.raw();

    return font_dorubout(rgb, left, right, ws);
#endif
}

/* Printer specific code to handle the painting of a string chunk. */
MyError font_paintchunk(const uint8_t *chunk,
                                const Point<OS::Millipoint>& position,
                                uint32_t length,
                                uint32_t pass,
                                CoreWS& ws)
{
    const FontPaintState& fontPaint = ws.fontPaint();
    int32_t x = position.x.raw();
    int32_t y = position.y.raw();
#if PDF_FONT_STUB
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    MyError err = nullptr;

    if (length == 0) {
        return nullptr;
    }

    if (pass == 2) {
        uint32_t new_rgb = font_getbgrgb(core_job_ws, jobWS);
        uint32_t *pending = &psWS.globaltempws.fontPlotting.pendingrubout_rgb;
        uint32_t pending_rgb = pending[0];
        int32_t pending_left = (int32_t)pending[1];

        if (new_rgb != pending_rgb) {
            err = font_dorubout(pending_rgb, pending_left, x, ws);
            if (err) {
                return err;
            }
            pending[0] = new_rgb;
            pending[1] = (uint32_t)x;
        }
        return nullptr;
    }

    uint32_t font_handle = fontPaint.m_font;
    uint32_t flags = fontPaint.m_flags;
    int32_t size_x = 0;
    int32_t size_y = 0;
    err = XFont_ReadDefn(font_handle,
                         (char *)psWS.expansionbuffer,
                         0x4C4C5546u,
                         &size_x, &size_y);
    if (err) {
        return err;
    }

    PrinterFontResolution resolution = font_resolve_printer_name(font_handle, jobWS, psWS);
    const char *pdf_font_name = resolution.name();

    char name_buf[80];
    char makepsfont_name[128];
    const char *resolved_name = font_makepsfont_resolve_name(pdf_font_name,
                                                              flags,
                                                              makepsfont_name,
                                                              (uint32_t)sizeof(makepsfont_name));
    const char *pdf_base_name = PrinterFontName::trimName(resolved_name, name_buf, sizeof(name_buf));
    bool symbolic = PrinterFontName::isPdfSymbolic(pdf_base_name);
    const char *mapped_name = PrinterFontName::mapToPdfBase14(pdf_base_name, &symbolic);
    PDF::FontEncoding fontEncoding = symbolic ? PDF::FontEncoding_BuiltIn
                                              : PDF::FontEncoding_WinAnsi;
    PDF::FontRecord* fontRecord = nullptr;
    err = jobWS.m_pdfDocument.registerFont(mapped_name, fontEncoding, psWS, fontRecord);
    if (err) {
        return err;
    }

    uint32_t rgb = font_getfgrgb(core_job_ws, jobWS);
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

    err = ensure_OScoords(jobWS, psWS);
    if (err) {
        return err;
    }

    int32_t start_x = x;
    int32_t start_y = y;
    int32_t end_x = fontPaint.m_paintEndPosition.x.raw();
    int32_t end_y = fontPaint.m_paintEndPosition.y.raw();
    if ((flags & FontPaintFlag_Reversed) != 0u) {
        start_x = fontPaint.m_paintEndPosition.x.raw();
        start_y = fontPaint.m_paintEndPosition.y.raw();
        end_x = x;
        end_y = y;
    }

    int32_t spaceaddX = fontPaint.m_adjustments.m_spaceAddX.raw();
    int32_t spaceaddY = fontPaint.m_adjustments.m_spaceAddY.raw();
    int32_t charaddX = fontPaint.m_adjustments.m_charAddX.raw();
    int32_t charaddY = fontPaint.m_adjustments.m_charAddY.raw();
    int32_t ulpos_signed = (int32_t)((int8_t)fontPaint.m_underlinePosition.raw());
    int32_t ulthick = fontPaint.m_underlineThickness.raw();

    int needs_positioning = 0;
    if ((flags & FontPaintFlag_Kern) != 0u) {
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
    uint8_t *render_alloc = nullptr;

    if ((flags & FontPaintFlag_Reversed) != 0u &&
        codeunit_count > 1u &&
        (needs_positioning || codeunit_bytes > 1u)) {
        if ((err = font_make_reversed_units(chunk, length, codeunit_bytes, &render_alloc)) != nullptr)
            return err;
        render_chunk = render_alloc;
    }

    int32_t font_size_16 = size_y;
    if (font_size_16 <= 0) {
        font_size_16 = size_x;
    }
    if (font_size_16 <= 0) {
        font_size_16 = 160;
    }

    Output output(psWS);

    if ((err = output.write("BT\n/F")) != nullptr)
        goto font_stub_cleanup;
    if ((err = output.write((int32_t)fontRecord->resourceId())) != nullptr)
        goto font_stub_cleanup;
    if ((err = output.write(' ')) != nullptr)
        goto font_stub_cleanup;
    if ((err = output.writeReal(font_size_16, 16)) != nullptr)
        goto font_stub_cleanup;
    if ((err = output.write(" Tf\n")) != nullptr)
        goto font_stub_cleanup;

    if (!needs_positioning) {
        if ((flags & FontPaintFlag_Matrix) != 0u) {
            const Draw::Matrix& m = fontPaint.m_matrix;
            int32_t tx = start_x + (m.e.raw() >> 8);
            int32_t ty = start_y + (m.f.raw() >> 8);
            err = font_output_text_matrix(m, tx, ty, psWS);
        } else {
            err = font_output_identity_text_matrix(start_x, start_y, psWS);
        }
        if (err) {
            goto font_stub_cleanup;
        }

        if ((flags & FontPaintFlag_Reversed) != 0u) {
            if (render_alloc != nullptr) {
                err = output_PSstring(render_chunk, length, psWS);
            } else {
                err = output_PSstringBackwards(chunk, length, psWS);
            }
        } else {
            err = output_PSstring(chunk, length, psWS);
        }
        if (err) {
            goto font_stub_cleanup;
        }

        if ((err = output.write("Tj\n")) != nullptr)
            goto font_stub_cleanup;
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
            if ((flags & FontPaintFlag_Matrix) != 0u) {
                const Draw::Matrix& m = fontPaint.m_matrix;
                int32_t tx = glyph_x + (m.e.raw() >> 8);
                int32_t ty = glyph_y + (m.f.raw() >> 8);
                err = font_output_text_matrix(m, tx, ty, psWS);
            } else {
                err = font_output_identity_text_matrix(glyph_x, glyph_y, psWS);
            }
            if (err) {
                goto font_stub_cleanup;
            }

            const uint8_t *glyph = render_chunk + (i * codeunit_bytes);
            if ((err = font_output_glyph_tj(glyph, codeunit_bytes, psWS)) != nullptr)
                goto font_stub_cleanup;
        }
    }

    err = output.write("ET\n");
    if (err) {
        goto font_stub_cleanup;
    }

    if (ulthick != 0) {
        err = font_draw_underline(flags,
                                  start_x, start_y,
                                  end_x, end_y,
                                  ulpos_signed, ulthick,
                                ws, jobWS, psWS);
        if (err) {
            goto font_stub_cleanup;
        }
    }

font_stub_cleanup:
    if (render_alloc != nullptr) {
        (void)rma_free(render_alloc);
    }
    return err;
#else
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    MyError err = nullptr;
#if PSDebugFont
    if ((err = output.write("% font_paintchunk\n")) != nullptr)
        return err;
#endif

    if (pass == 2) {
        uint32_t new_rgb = font_getbgrgb(core_job_ws, jobWS);
        uint32_t *pending = &psWS.globaltempws.fontPlotting.pendingrubout_rgb;
        uint32_t pending_rgb = pending[0];
        int32_t pending_left = (int32_t)pending[1];

        if (new_rgb != pending_rgb) {
            err = font_dorubout(handle, ws, core_job_ws,
                                jobWS, psWS,
                                pending_rgb, pending_left, x);
            if (err) {
                return err;
            }
            pending[0] = new_rgb;
            pending[1] = (uint32_t)x;
        }
        return nullptr;
    }

    uint32_t font_handle = fontPaint.m_font;
    int font_changed = 0;

#if PSTextSpeedUps
    GraphicsContext& ctx(jobWS.m_context.current());
    if (ctx.m_font != font_handle) {
        ctx.m_font = font_handle;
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
        err = XFont_ReadDefn((int32_t)font_handle,
                             (char *)psWS.expansionbuffer,
                             0x4C4C5546u,
                             &size_x, &size_y);
        if (err) {
            return err;
        }

        PrinterFontResolution resolution = font_resolve_printer_name(font_handle, jobWS, psWS);
        const char *ps_font_name = resolution.name();
#if PSDebugFont
        if (resolution.fromCache()) {
            (void)output.write("% Font handle ");
            (void)output.writeSpace((int32_t)font_handle);
            (void)output.write(" maps to ");
            (void)output.write(ps_font_name);
            (void)output.write('\n');
        }
        if (resolution.wasDeclared()) {
            (void)output.write("% Mapping font handle ");
            (void)output.writeSpace((int32_t)font_handle);
            (void)output.write(" to ");
            (void)output.write(ps_font_name);
            (void)output.write('\n');
        }
#endif

        if ((err = output.write('/')) != nullptr)
            return err;
        const char *p = ps_font_name;
        while ((unsigned char)*p >= 32) {
            unsigned char ch = (unsigned char)*p++;
            if (ch == '*') {
                continue;
            }
            if ((err = output.write(ch)) != nullptr)
                return err;
        }
        if ((err = output.write(' ')) != nullptr)
            return err;
        if ((err = output_coordpair(size_x, size_y, psWS)) != nullptr)
            return err;
        if ((err = output.write("Fn\n")) != nullptr)
            return err;
    }

    uint32_t flags = fontPaint.m_flags;

    if ((flags & FontPaintFlag_Reversed) != 0) {
        err = output_PSstringBackwards(chunk, length, psWS);
    } else {
        err = output_PSstring(chunk, length, psWS);
    }
    if (err) {
        return err;
    }

    uint32_t rgb = font_getfgrgb(core_job_ws, jobWS);
    if ((err = colour_setrealrgb(rgb, ws)) != nullptr)
        return err;
#if PSCoordSpeedUps
    if ((err = colour_ensure(ws)) != nullptr)
        return err;
#endif

#if PSDebugFont
    if ((err = output.write("\n% fontpaint_flags = ")) != nullptr)
        return err;
    if ((err = output.writeSpace((int32_t)flags)) != nullptr)
        return err;
    if ((err = output.write('\n')) != nullptr)
        return err;
#endif

    if ((flags & FontPaintFlag_Matrix) != 0) {
        if ((err = output.write("GS ")) != nullptr)
            return err;

        const Draw::Matrix& m = fontPaint.m_matrix;
        if ((err = output_coordpair(m.a.raw(), m.b.raw(), psWS)) != nullptr)
            return err;
        if ((err = output_coordpair(m.c.raw(), m.d.raw(), psWS)) != nullptr)
            return err;
        int32_t tx = m.e.raw() << 8;
        int32_t ty = m.f.raw() << 8;
        if ((err = output_coordpair(tx, ty, psWS)) != nullptr)
            return err;

        int32_t start_x = x;
        int32_t start_y = y;
        if ((flags & FontPaintFlag_Reversed) != 0) {
            start_x = fontPaint.m_paintEndPosition.x.raw();
            start_y = fontPaint.m_paintEndPosition.y.raw();
        }
        if ((err = output_coordpair(start_x, start_y, psWS)) != nullptr)
            return err;

        if ((err = output.write("T SDM\n")) != nullptr)
            return err;
    }

    int32_t spaceaddX = fontPaint.m_adjustments.m_spaceAddX.raw();
    int32_t spaceaddY = fontPaint.m_adjustments.m_spaceAddY.raw();
    int32_t charaddX = fontPaint.m_adjustments.m_charAddX.raw();
    int32_t charaddY = fontPaint.m_adjustments.m_charAddY.raw();

    if ((spaceaddX | spaceaddY | charaddX | charaddY) != 0) {
        if ((err = output_coordpair(spaceaddX, spaceaddY, psWS)) != nullptr)
            return err;
#if PSAxisAlignedJustification
        if ((flags & FontPaintFlag_Matrix) != 0) {
            if ((err = output.write("IT ")) != nullptr)
                return err;
        }
#endif

        if ((err = output.write("32 ")) != nullptr)
            return err;

        if ((err = output_coordpair(charaddX, charaddY, psWS)) != nullptr)
            return err;
#if PSAxisAlignedJustification
        if ((flags & FontPaintFlag_Matrix) != 0) {
            if ((err = output.write("IT ")) != nullptr)
                return err;
        }
#endif

        int32_t scan_x = BigNum;
        int32_t scan_y = BigNum;
        err = XFont_ScanString((int32_t)font_handle, chunk, 0x180u,
                               &scan_x, &scan_y, nullptr, length, nullptr);
        if (err) {
            return err;
        }
        if ((err = output_coordpair(scan_x, scan_y, psWS)) != nullptr)
            return err;

        int32_t ulpos = fontPaint.m_underlinePosition.raw();
        int32_t ulthick = fontPaint.m_underlineThickness.raw();
        if (ulthick != 0) {
            int32_t start_x = x;
            int32_t start_y = y;
            int32_t end_x = fontPaint.m_paintEndPosition.x.raw();
            int32_t end_y = fontPaint.m_paintEndPosition.y.raw();

            if ((flags & FontPaintFlag_Reversed) == 0) {
                end_x -= start_x;
                end_y -= start_y;
            } else {
                end_x = start_x - end_x;
                end_y = start_y - end_y;
            }

            int32_t ulpos_signed = (int32_t)((int8_t)ulpos);
            if ((err = output_coordpair(end_x, end_y, psWS)) != nullptr)
                return err;
#if PSAxisAlignedJustification
            if ((flags & FontPaintFlag_Matrix) != 0) {
                if ((err = output.write("IT ")) != nullptr)
                    return err;
            }
#endif

            if ((err = output_coordpair(ulpos_signed, ulthick, psWS)) != nullptr)
                return err;
        }

        int32_t start_x = 0;
        int32_t start_y = 0;
        if ((flags & FontPaintFlag_Matrix) == 0) {
            if ((flags & FontPaintFlag_Reversed) == 0) {
                start_x = x;
                start_y = y;
            } else {
                start_x = fontPaint.m_paintEndPosition.x.raw();
                start_y = fontPaint.m_paintEndPosition.y.raw();
            }
        }
        if ((err = output_coordpair(start_x, start_y, psWS)) != nullptr)
            return err;

        if (ulthick != 0) {
            if ((err = output.write("U")) != nullptr)
                return err;
        }

        if ((err = output.write("J")) != nullptr)
            return err;
    } else {
        int32_t scan_x = BigNum;
        int32_t scan_y = BigNum;
        err = XFont_ScanString((int32_t)font_handle, chunk, 0x180u,
                               &scan_x, &scan_y, nullptr, length, nullptr);
        if (err) {
            return err;
        }
        if ((err = output_coordpair(scan_x, scan_y, psWS)) != nullptr)
            return err;

        int32_t start_x = 0;
        int32_t start_y = 0;
        if ((flags & FontPaintFlag_Matrix) == 0) {
            if ((flags & FontPaintFlag_Reversed) == 0) {
                start_x = x;
                start_y = y;
            } else {
                start_x = fontPaint.m_paintEndPosition.x.raw();
                start_y = fontPaint.m_paintEndPosition.y.raw();
            }
        }
        if ((err = output_coordpair(start_x, start_y, psWS)) != nullptr)
            return err;

        int32_t ulpos = fontPaint.m_underlinePosition.raw();
        int32_t ulthick = fontPaint.m_underlineThickness.raw();
        if (ulthick != 0) {
            int32_t ulpos_signed = (int32_t)((int8_t)ulpos);
            if ((err = output_coordpair(ulpos_signed, ulthick, psWS)) != nullptr)
                return err;

            if ((flags & FontPaintFlag_Kern) != 0) {
                int32_t kern_x = BigNum;
                int32_t kern_y = BigNum;
                err = XFont_ScanString((int32_t)font_handle, chunk, 0x380u,
                                       &kern_x, &kern_y, nullptr, length, nullptr);
                if (err) {
                    return err;
                }
                if ((err = output_coordpair(kern_x, kern_y, psWS)) != nullptr)
                    return err;
            }

            if ((err = output.write("U")) != nullptr)
                return err;
        }
    }

    if ((flags & FontPaintFlag_Kern) != 0) {
        if ((err = output.write("K")) != nullptr)
            return err;
    }

    if ((err = output.write("Tx\n")) != nullptr)
        return err;

    if ((flags & FontPaintFlag_Matrix) != 0) {
        if ((err = output.write("GR\n")) != nullptr)
            return err;
    }

    return nullptr;
#endif
}

/* The string colour setting routines. */
MyError font_bg(uint32_t gcol,
                        CoreWS& ws)
{
#if PDF_FONT_STUB
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    jobWS.fontColours().current().setBackgroundGcol(gcol);
    return nullptr;
#else
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSDebugFont
    MyError err = output.write("% font_bg\n");
    if (err) {
        return err;
    }
#else
    (void)psWS;
#endif

    jobWS.fontColours().current().setBackgroundGcol(gcol);
    return nullptr;
#endif
}

MyError font_fg(uint32_t gcol,
                        CoreWS& ws)
{
#if PDF_FONT_STUB
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    jobWS.fontColours().current().setForegroundGcol(gcol);
    return nullptr;
#else
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSDebugFont
    MyError err = output.write("%! font_fg\n");
    if (err) {
        return err;
    }
#else
    (void)psWS;
#endif

    jobWS.fontColours().current().setForegroundGcol(gcol);
    return nullptr;
#endif
}

MyError font_absbg(uint32_t bbGGRR00,
                           CoreWS& ws)
{
#if PDF_FONT_STUB
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    jobWS.fontColours().current().setBackgroundRgb(bbGGRR00);
    return nullptr;
#else
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSDebugFont
    MyError err = output.write("% font_absbg\n");
    if (err) {
        return err;
    }
#else
    (void)psWS;
#endif

    jobWS.fontColours().current().setBackgroundRgb(bbGGRR00);
    return nullptr;
#endif
}

MyError font_absfg(uint32_t bbGGRR00,
                           CoreWS& ws)
{
#if PDF_FONT_STUB
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    jobWS.fontColours().current().setForegroundRgb(bbGGRR00);
    return nullptr;
#else
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSDebugFont
    MyError err = output.write("% font_absfg\n");
    if (err) {
        return err;
    }
#else
    (void)psWS;
#endif

    jobWS.fontColours().current().setForegroundRgb(bbGGRR00);
    return nullptr;
#endif
}

MyError font_coloffset(int32_t offset,
                               CoreWS& ws)
{
#if PDF_FONT_STUB
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    jobWS.fontColours().current().setForegroundOffset(offset);
    return nullptr;
#else
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSDebugFont
    MyError err = output.write("% font_coloffset\n");
    if (err) {
        return err;
    }
#else
    (void)psWS;
#endif

    jobWS.fontColours().current().setForegroundOffset(offset);
    return nullptr;
#endif
}

MyError font_savecolours(CoreWS& ws)
{
#if PDF_FONT_STUB
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    jobWS.fontColours().save();
    return nullptr;
#else
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSDebugFont
    MyError err = output.write("% font_savecolours\n");
    if (err) {
        return err;
    }
#else
    (void)psWS;
#endif

    jobWS.fontColours().save();
    return nullptr;
#endif
}

MyError font_restorecolours(int32_t handle,
                                    CoreWS& ws)
{
#if PDF_FONT_STUB
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    (void)handle;
    jobWS.fontColours().restore();
    return nullptr;
#else
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS& jobWS = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    (void)handle;
    (void)psWS;

    jobWS.fontColours().restore();
    return nullptr;
#endif
}
