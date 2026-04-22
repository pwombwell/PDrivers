#include "Core/PDriver.h"
#include "Font.h"

#include "Colour.h"
#include "JobWS.h"
#include "Output.h"
#include "PDriverPS.h"
#define PDRIVERPS_PRIVATE_NO_COMPAT_MACROS
#include "Private.h"

#include "Common/PrinterFontName.h"
#include "Core/Colour.h"
#include "Core/Constants.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <stddef.h>
#include <stdint.h>

static MyError font_restorecolours(CoreWS& ws);

static JobWS& currentJobWS(CoreWS& ws)
{
    return *(JobWS*)ws.currentJob();
}

#if BeingDeveloped
static const char forcekerns_name[] = "PDriver$PSForceKerning";
#endif

/* Routines to get the correct RGB value for the foreground/background font colours. */
static uint32_t font_getfgrgb(const JobWS& jobWS)
{
    const FontColourState& colours(jobWS.fontColours().current());
    if (!colours.foregroundUsesGcol()) {
        return colours.foregroundRgb();
    }

    uint32_t gcol = colours.foregroundGcolWithOffset();
    return gcol_lookup(gcol << 8, jobWS);
}

static uint32_t font_getbgrgb(const JobWS& jobWS)
{
    const FontColourState& colours(jobWS.fontColours().current());
    if (!colours.backgroundUsesGcol()) {
        return colours.backgroundRgb();
    }

    uint32_t gcol = colours.backgroundGcol();
    return gcol_lookup(gcol << 8, jobWS);
}

/* Subroutine to print a chunk of rubout box. */
static MyError font_dorubout(CoreWS& ws,
                             JobWS& jobWS,
                             Output& output,
                             uint32_t bbGGRR00,
                             int32_t left,
                             int32_t right)
{
    const FontPaintState& fontPaint = ws.fontPaint();
    (void)jobWS;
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

    MyError err = colour_setrealrgb(bbGGRR00, *ws.currentJob());
    if (err) {
        return err;
    }
#if PSCoordSpeedUps
    err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif

    err = output_coordpair(left, box_bottom, output);
    if (err) {
        return err;
    }
    err = output_coordpair(right, box_top, output);
    if (err) {
        return err;
    }
    return output.write("Bx fill\n");
}

static void invalidate_fontstack(FontHandle font,
                                 JobWS& jobWS,
                                 PDriverWS& psWS)
{
#if PSTextSpeedUps
    jobWS.m_context.invalidate(font);
#else
    FontHandle *current = (FontHandle *)&psWS.globaltempws.fontPlotting.currentPSfont;
    if (*current == font) {
        *current = 0xFFFFFFFFu;
    }
#endif
}

static PrinterFontResolution font_resolve_printer_name(FontHandle fontHandle,
                                                       JobWS& jobWS,
                                                       PDriverWS& psWS)
{
    FontBlockEnumerationRecord* enumRecord =
        (FontBlockEnumerationRecord*)psWS.globaltempws.fontPlotting.enumeration_buf;

    return PrinterFontName::resolveForHandle(fontHandle,
                                             psWS.expansionbuffer,
                                             jobWS.document().verbose(),
                                             jobWS.document().fonts().fontMapping(),
                                             *enumRecord,
                                             FontBlockWord(PDriverMiscOp_PS_Font),
                                             FontBlockWord(PDriverMiscOp_PS_DF));
}

/* Printer specific code for SWI PDriver_DeclareFont. */
MyError font_declare(const char *name, uint32_t flags, CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    JobWS& jobWS = (JobWS&)coreJob;
    PDriverWS& psWS = (PDriverWS&)ws;
    Output output(jobWS);
    PS::FontCatalogue& fonts(jobWS.document().fonts());

#if BeingDeveloped
    int32_t len = -1;
    MyError dev_err = OS::xreadVarValSize(forcekerns_name, nullptr, &len, 0);
    if (!dev_err && len != 0) {
        flags |= 2u;
    }
#endif

    if (name == nullptr) {
        if (!fonts.hasDeclaredFonts()) {
            fonts.resetDeclaredFonts();
        }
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
    void* block;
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
        err = output.write(c);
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
    fonts.addDeclaredFont(node);
    return nullptr;
}

/* Invalidate any references to the font handle in the font stack. */
MyError font_losefont(FontHandle handle, CoreJobWS& coreJob)
{
    PDriverWS& ws = (PDriverWS&)CoreWS::instance();
    JobWS& job = (JobWS&)coreJob;
    const FontPaintState& fontPaint = ws.fontPaint();
    if (handle == 0) {
        font_fontslost(coreJob);
        return nullptr;
    }

    invalidate_fontstack(handle, job, ws);
    job.document().fonts().clearMappedFont(handle);
    return nullptr;
}

void font_fontslost(CoreJobWS& coreJob)
{
    JobWS& jobWS = (JobWS&)coreJob;
    PDriverWS& psWS = (PDriverWS&)CoreWS::instance();
    for (int32_t idx = 255; idx >= 0; --idx) {
        invalidate_fontstack((uint32_t)idx, jobWS, psWS);
    }
    jobWS.document().fonts().clearMappings();
}

/* The string initialisation routine. */
MyError font_stringstart(uint32_t *max_chars_minus1,
                                 uint32_t *passes,
                                 CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    JobWS& jobWS = (JobWS&)coreJob;
    const FontPaintState& fontPaint = ws.fontPaint();
    PDriverWS& psWS = (PDriverWS&)ws;
    Output output(jobWS);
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

    return ensure_textcoords(output, jobWS);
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
    err = output_gsave(output, jobWS);
    if (err) {
        return err;
    }
    err = output_coordpair(scale_x, scale_y, output);
    if (err) {
        return err;
    }
    return output.write("TS\n");
#endif
}

/* The string finalisation routine. */
MyError font_stringend(CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    JobWS& jobWS = (JobWS&)coreJob;
    Output output(jobWS);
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
    return output_grestore(output, jobWS);
#endif
}

/* The pass initialisation routine. */
MyError font_passstart(uint32_t pass, CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    JobWS& jobWS = (JobWS&)coreJob;
    const FontPaintState& fontPaint = ws.fontPaint();
    PDriverWS& psWS = (PDriverWS&)ws;
    Output output(jobWS);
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
    pending[1] = (uint32_t)fontPaint.m_ruboutBox.x0.raw();
    return nullptr;
}

/* The pass finalisation routine. */
MyError font_passend(uint32_t pass,
                             CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    JobWS& jobWS = (JobWS&)coreJob;
    const FontPaintState& fontPaint = ws.fontPaint();
    PDriverWS& psWS = (PDriverWS&)ws;
    Output output(jobWS);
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

    return font_dorubout(ws, jobWS, output, rgb, left, right);
}

/* Printer specific code to handle the painting of a string chunk. */
MyError font_paintchunk(const uint8_t *chunk,
                                const Point<OS::Millipoint>& position,
                                uint32_t length,
                                uint32_t pass,
                                CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    int32_t x = position.x.raw();
    int32_t y = position.y.raw();
    JobWS& jobWS = (JobWS&)coreJob;
    const FontPaintState& fontPaint = ws.fontPaint();
    PDriverWS& psWS = (PDriverWS&)ws;
    Output output(jobWS);
    MyError err = nullptr;
#if PSDebugFont
    err = output.write("% font_paintchunk\n");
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
                                output,
                                pending_rgb, pending_left, x);
            if (err) {
                return err;
            }
            pending[0] = new_rgb;
            pending[1] = (uint32_t)x;
        }
        return nullptr;
    }

    FontHandle font_handle = fontPaint.m_font;
    bool font_changed = false;

#if PSTextSpeedUps
    GraphicsContext& ctx(jobWS.m_context.current());
    if (ctx.m_font != font_handle) {
        ctx.m_font = font_handle;
        font_changed = true;
    }
#else
    uint32_t *current = &psWS.globaltempws.fontPlotting.currentPSfont;
    if (*current != font_handle) {
        *current = font_handle;
        font_changed = true;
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

        PrinterFontResolution resolution = font_resolve_printer_name(font_handle, jobWS, psWS);
        const char *ps_font_name = resolution.name();
#if PSDebugFont
        if (resolution.fromCache()) {
            (void)output.write("% Font handle ");
            (void)output.write((int32_t)font_handle);
            (void)output.write(" maps to ");
            (void)output.write(ps_font_name);
            (void)output.write('\n');
        }
        if (resolution.wasDeclared()) {
            (void)output.write("% Mapping font handle ");
            (void)output.write((int32_t)font_handle);
            (void)output.write(" to ");
            (void)output.write(ps_font_name);
            (void)output.write('\n');
        }
#endif

        err = output.write('/');
        if (err) {
            return err;
        }
        const char *p = ps_font_name;
        while ((unsigned char)*p >= 32) {
            unsigned char ch = (unsigned char)*p++;
            if (ch == '*') {
                continue;
            }
            err = output.write(ch);
            if (err) {
                return err;
            }
        }
        err = output.write(' ');
        if (err) {
            return err;
        }
        err = output_coordpair(size_x, size_y, output);
        if (err) {
            return err;
        }
        err = output.write("Fn\n");
        if (err) {
            return err;
        }
    }

    uint32_t flags = fontPaint.m_flags;

    if ((flags & FontPaintFlag_Reversed) != 0) {
        err = output_PSstringBackwards(chunk, length, output);
    } else {
        err = output_PSstring(chunk, length, output);
    }
    if (err) {
        return err;
    }

    uint32_t rgb = font_getfgrgb(jobWS);
    err = colour_setrealrgb(rgb, jobWS);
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
    err = output.write("\n% fontpaint_flags = ");
    if (err) {
        return err;
    }
    err = output.write((int32_t)flags);
    if (err) {
        return err;
    }
    err = output.write('\n');
    if (err) {
        return err;
    }
#endif

    if ((flags & FontPaintFlag_Matrix) != 0) {
        if ((err = output.write("GS ")) != nullptr)
            return err;

        const Draw::Matrix& m = fontPaint.m_matrix;
        if ((err = output_coordpair(m.a.raw(), m.b.raw(), output)) != nullptr)
            return err;
        if ((err = output_coordpair(m.c.raw(), m.d.raw(), output)) != nullptr)
            return err;

        // since the SDM operator is organised for Draw-style transformations, it divides
        // the translational part by 256 - this is *not* required for the font transformation,
        // so is countered here (easier than defining font-specific version of SDM in prologue)
        int32_t tx = m.e.raw() << 8;
        int32_t ty = m.f.raw() << 8;
        if ((err = output_coordpair(tx, ty, output)) != nullptr)
            return err;

        int32_t start_x = x;
        int32_t start_y = y;
        if ((flags & FontPaintFlag_Reversed) != 0) {
            start_x = fontPaint.m_paintEndPosition.x.raw();
            start_y = fontPaint.m_paintEndPosition.y.raw();
        }
        err = output_coordpair(start_x, start_y, output);
        if (err) {
            return err;
        }

        err = output.write("T SDM\n");
        if (err) {
            return err;
        }
    }

    int32_t spaceaddX = fontPaint.m_adjustments.m_spaceAddX.raw();
    int32_t spaceaddY = fontPaint.m_adjustments.m_spaceAddY.raw();
    int32_t charaddX = fontPaint.m_adjustments.m_charAddX.raw();
    int32_t charaddY = fontPaint.m_adjustments.m_charAddY.raw();

    if ((spaceaddX | spaceaddY | charaddX | charaddY) != 0) {
        err = output_coordpair(spaceaddX, spaceaddY, output);
        if (err) {
            return err;
        }
#if PSAxisAlignedJustification
        if ((flags & FontPaintFlag_Matrix) != 0) {
            err = output.write("IT ");
            if (err) {
                return err;
            }
        }
#endif

        err = output.write("32 ");
        if (err) {
            return err;
        }

        err = output_coordpair(charaddX, charaddY, output);
        if (err) {
            return err;
        }
#if PSAxisAlignedJustification
        if ((flags & FontPaintFlag_Matrix) != 0) {
            err = output.write("IT ");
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
        err = output_coordpair(scan_x, scan_y, output);
        if (err) {
            return err;
        }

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
            err = output_coordpair(end_x, end_y, output);
            if (err) {
                return err;
            }
#if PSAxisAlignedJustification
            if ((flags & FontPaintFlag_Matrix) != 0) {
                err = output.write("IT ");
                if (err) {
                    return err;
                }
            }
#endif

            err = output_coordpair(ulpos_signed, ulthick, output);
            if (err) {
                return err;
            }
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
        err = output_coordpair(start_x, start_y, output);
        if (err) {
            return err;
        }

        if (ulthick != 0) {
            err = output.write("U");
            if (err) {
                return err;
            }
        }

        err = output.write("J");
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
        err = output_coordpair(scan_x, scan_y, output);
        if (err) {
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
        err = output_coordpair(start_x, start_y, output);
        if (err) {
            return err;
        }

        int32_t ulpos = fontPaint.m_underlinePosition.raw();
        int32_t ulthick = fontPaint.m_underlineThickness.raw();
        if (ulthick != 0) {
            int32_t ulpos_signed = (int32_t)((int8_t)ulpos);
            err = output_coordpair(ulpos_signed, ulthick, output);
            if (err) {
                return err;
            }

            if ((flags & FontPaintFlag_Kern) != 0) {
                int32_t kern_x = BigNum;
                int32_t kern_y = BigNum;
                err = XFont_ScanString(font_handle, chunk, 0x380u,
                                       &kern_x, &kern_y, nullptr, length, nullptr);
                if (err) {
                    return err;
                }
                err = output_coordpair(kern_x, kern_y, output);
                if (err) {
                    return err;
                }
            }

            err = output.write("U");
            if (err) {
                return err;
            }
        }
    }

    if ((flags & FontPaintFlag_Kern) != 0) {
        err = output.write("K");
        if (err) {
            return err;
        }
    }

    err = output.write("Tx\n");
    if (err) {
        return err;
    }

    if ((flags & FontPaintFlag_Matrix) != 0) {
        err = output.write("GR\n");
        if (err) {
            return err;
        }
    }

    return nullptr;
}

/* The string colour setting routines. */
MyError font_bg(uint32_t gcol,
                CoreJobWS& coreJob)
{
    JobWS& jobWS = (JobWS&)coreJob;
    Output output(jobWS);
#if PSDebugFont
    MyError err = output.write("% font_bg\n");
    if (err) {
        return err;
    }
#else
    (void)output;
#endif

    jobWS.fontColours().current().setBackgroundGcol(gcol);
    return nullptr;
}

MyError font_fg(uint32_t gcol,
                CoreJobWS& coreJob)
{
    JobWS& jobWS = (JobWS&)coreJob;
    Output output(jobWS);
#if PSDebugFont
    MyError err = output.write("%! font_fg\n");
    if (err) {
        return err;
    }
#else
    (void)output;
#endif

    jobWS.fontColours().current().setForegroundGcol(gcol);
    return nullptr;
}

MyError font_absbg(uint32_t bbGGRR00,
                   CoreJobWS& coreJob)
{
    JobWS& jobWS = (JobWS&)coreJob;
    Output output(jobWS);
#if PSDebugFont
    MyError err = output.write("% font_absbg\n");
    if (err) {
        return err;
    }
#else
    (void)output;
#endif

    jobWS.fontColours().current().setBackgroundRgb(bbGGRR00);
    return nullptr;
}

MyError font_absfg(uint32_t bbGGRR00,
                   CoreJobWS& coreJob)
{
    JobWS& jobWS = (JobWS&)coreJob;
    Output output(jobWS);
#if PSDebugFont
    MyError err = output.write("% font_absfg\n");
    if (err) {
        return err;
    }
#else
    (void)output;
#endif

    jobWS.fontColours().current().setForegroundRgb(bbGGRR00);
    return nullptr;
}

MyError font_coloffset(int32_t offset,
                                CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    JobWS& jobWS = (JobWS&)coreJob;
    Output output(jobWS);
#if PSDebugFont
    MyError err = output.write("% font_coloffset\n");
    if (err) {
        return err;
    }
#else
    (void)output;
#endif

    jobWS.fontColours().current().setForegroundOffset(offset);
    return nullptr;
}

MyError font_savecolours(CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    JobWS& jobWS = (JobWS&)coreJob;
    Output output(jobWS);
#if PSDebugFont
    MyError err = output.write("% font_savecolours\n");
    if (err) {
        return err;
    }
#else
    (void)output;
#endif

    jobWS.fontColours().save();
    return nullptr;
}

static MyError font_restorecolours(CoreWS& ws)
{
    JobWS& jobWS = currentJobWS(ws);

    jobWS.fontColours().restore();
    return nullptr;
}
