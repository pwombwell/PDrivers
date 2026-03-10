#include "Core/PDriver.h"
#include "Font.h"

#include "Colour.h"
#include "PDriverPS.h"
#define PDRIVERPS_PRIVATE_NO_COMPAT_MACROS
#include "Private.h"

#include "Core/Colour.h"
#include "Core/Constants.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <stddef.h>
#include <stdint.h>

extern const uint32_t PDriverMiscOp_PS_Font;
extern const uint32_t PDriverMiscOp_PS_DF;


static const char defaultfont[] = "Courier";
static const char NullString[] = "XXXX";

static _kernel_oserror *font_restorecolours(CoreWS& ws);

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
static _kernel_oserror *font_dorubout(CoreWS& ws,
                                    JobWS& jobWS,
                                    PDriverWS& psWS,
                                    uint32_t bbGGRR00,
                                    int32_t left,
                                    int32_t right) {
    const FontPaintState& fontPaint = ws.fontPaint();
    (void)jobWS;
    int32_t box_left = fontPaint.m_ruboutBox.x0;
    int32_t box_bottom = fontPaint.m_ruboutBox.y0;
    int32_t box_right = fontPaint.m_ruboutBox.x1;
    int32_t box_top = fontPaint.m_ruboutBox.y1;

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

    _kernel_oserror *err = colour_setrealrgb(bbGGRR00, ws);
    if (err) {
        return err;
    }
#if PSCoordSpeedUps
    err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif

    err = output_coordpair(left, box_bottom, psWS);
    if (err) {
        return err;
    }
    err = output_coordpair(right, box_top, psWS);
    if (err) {
        return err;
    }
    return output_immstring("Bx fill\n", psWS);
}

static void invalidate_fontstack(FontHandle font,
                                 JobWS& jobWS,
                                 PDriverWS& psWS)
{
#if PSTextSpeedUps
    uint32_t *base = jobWS.currentfonts;
    uint32_t *end = jobWS.currentfontptr;
    if (end < base) {
        return;
    }

    for (uint32_t *ptr = base; ptr <= end; ++ptr) {
        if (*ptr == font) {
            *ptr = 0xFFFFFFFFu;
        }
    }
#else
    FontHandle *current = (FontHandle *)&psWS.globaltempws.fontPlotting.currentPSfont;
    if (*current == font) {
        *current = 0xFFFFFFFFu;
    }
#endif
}

/* Printer specific code for SWI PDriver_DeclareFont. */
_kernel_oserror *font_declare(const char *name,
                             uint32_t flags,
                             CoreWS& ws)
{
    JobWS& jobWS = (JobWS&)ws.currentws;
    const FontPaintState& fontPaint = ws.fontPaint();
    PDriverWS& psWS = (PDriverWS&)ws;
    PsFontCatalog& fonts(jobWS.document().fonts());

#if BeingDeveloped
    int32_t len = -1;
    _kernel_oserror *dev_err = OS::xreadVarVal(forcekerns_name, nullptr, &len, 0);
    if (!dev_err && len != 0) {
        flags |= 2u;
    }
#endif

    if (name == nullptr) {
        if (!fonts.hasDeclaredFonts()) {
            fonts.resetDeclaredFonts();
        }
#if PSDebugFont
        _kernel_oserror *err = output_immstring("% End of declared fonts\n", psWS);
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
    _kernel_oserror *err = rma_claim(size, block);
    if (err) {
        return err;
    }

#if PSDebugFont
    err = output_immstring("% Declare font '", psWS);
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
        err = output_character((uint8_t)ch, psWS);
        if (err) {
            return err;
        }
#endif
        idx++;
    }

#if PSDebugFont
    err = output_immstring("'\n", psWS);
    if (err) {
        return err;
    }
#endif

    DeclaredFont *node = (DeclaredFont *)block;
    fonts.addDeclaredFont(node);
    return nullptr;
}

/* Invalidate any references to the font handle in the font stack. */
_kernel_oserror *font_losefont(FontHandle handle,
                              CoreWS& ws)
{
    JobWS& jobWS = (JobWS&)ws.currentws;
    const FontPaintState& fontPaint = ws.fontPaint();
    PDriverWS& psWS = (PDriverWS&)ws;
    if (handle == 0) {
        font_fontslost(ws);
        return nullptr;
    }

    invalidate_fontstack(handle, jobWS, psWS);
    jobWS.document().fonts().clearMappedFont(handle);
    return nullptr;
}

void font_fontslost(CoreWS& ws)
{
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
    for (int32_t idx = 255; idx >= 0; --idx) {
        invalidate_fontstack((uint32_t)idx, jobWS, psWS);
    }
    jobWS.document().fonts().clearMappings();
}

/* The string initialisation routine. */
_kernel_oserror *font_stringstart(uint32_t *max_chars_minus1,
                                 uint32_t *passes,
                                 CoreWS& ws)
{
    JobWS& jobWS = (JobWS&)ws.currentws;
    const FontPaintState& fontPaint = ws.fontPaint();
    PDriverWS& psWS = (PDriverWS&)ws;
    _kernel_oserror *err = nullptr;
#if PSDebugFont
    err = output_immstring("% font_stringstart\n", psWS);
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
    return output_immstring("TS\n", psWS);
#endif
}

/* The string finalisation routine. */
_kernel_oserror *font_stringend(CoreWS& ws)
{
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
#if PSCoordSpeedUps
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_stringend\n", psWS);
    if (err) {
        return err;
    }
#endif
    (void)jobWS;
    return nullptr;
#else
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_stringend\n", psWS);
    if (err) {
        return err;
    }
#endif
    return output_grestore(jobWS, psWS);
#endif
}

/* The pass initialisation routine. */
_kernel_oserror *font_passstart(uint32_t pass, CoreWS& ws)
{
    JobWS& jobWS = (JobWS&)ws.currentws;
    const FontPaintState& fontPaint = ws.fontPaint();
    PDriverWS& psWS = (PDriverWS&)ws;
    _kernel_oserror *err = nullptr;
#if PSDebugFont
    err = output_immstring("% font_passstart\n", psWS);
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
    pending[1] = (uint32_t)fontPaint.m_ruboutBox.x0;
    return nullptr;
}

/* The pass finalisation routine. */
_kernel_oserror *font_passend(uint32_t pass,
                             CoreWS& ws)
{
    JobWS& jobWS = (JobWS&)ws.currentws;
    const FontPaintState& fontPaint = ws.fontPaint();
    PDriverWS& psWS = (PDriverWS&)ws;
    if (pass != 2) {
        return nullptr;
    }

#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_passend\n", psWS);
    if (err) {
        return err;
    }
#endif

    uint32_t *pending = &psWS.globaltempws.fontPlotting.pendingrubout_rgb;
    uint32_t rgb = pending[0];
    int32_t left = (int32_t)pending[1];
    int32_t right = fontPaint.m_ruboutBox.x1;

    return font_dorubout(ws, jobWS, psWS, rgb, left, right);
}

/* Printer specific code to handle the painting of a string chunk. */
_kernel_oserror *font_paintchunk(const uint8_t *chunk,
                                int32_t x,
                                int32_t y,
                                uint32_t length,
                                uint32_t pass,
                                CoreWS& ws)
{
    JobWS& jobWS = (JobWS&)ws.currentws;
    const FontPaintState& fontPaint = ws.fontPaint();
    PDriverWS& psWS = (PDriverWS&)ws;
    PsFontCatalog& fonts(jobWS.document().fonts());
    _kernel_oserror *err = nullptr;
#if PSDebugFont
    err = output_immstring("% font_paintchunk\n", psWS);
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
                                psWS,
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
    int font_changed = 0;

#if PSTextSpeedUps
    FontHandle *fontptr = jobWS.currentfontptr;
    if (fontptr != nullptr && *fontptr != font_handle) {
        *fontptr = font_handle;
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
        err = XFont_ReadDefn(font_handle,
                             (char *)psWS.expansionbuffer,
                             0x4C4C5546u,
                             &size_x, &size_y);
        if (err) {
            return err;
        }

        const char *font_name = (const char *)psWS.expansionbuffer;
        const char *ps_font_name = nullptr;

        const char *mapped = fonts.mappedFont(font_handle);
        if (mapped != 0) {
            ps_font_name = mapped;
#if PSDebugFont
            (void)output_immstring("% Font handle ", psWS);
            (void)output_numberspace((int32_t)font_handle, psWS);
            (void)output_immstring(" maps to ", psWS);
            (void)output_immstring(ps_font_name, psWS);
            (void)output_character('\n', psWS);
#endif
        } else if (jobWS.document().verbose()) {
            const char* namePtr = FontString(font_name).locateName();
            if (namePtr == nullptr) {
                ps_font_name = defaultfont;
            } else {
                ps_font_name = namePtr;
                char* mutableName = (char*)ps_font_name;
                while (*mutableName != '\0' && *mutableName != '\\') {
                    mutableName++;
                }
                *mutableName = '\0';
            }
        } else {
            const char *match = nullptr;
            FontBlockEnumerationRecord* enumRecord =
                (FontBlockEnumerationRecord*)psWS.globaltempws.fontPlotting.enumeration_buf;
            uint32_t handle_state = 0;
            uint32_t flags_state = 0;
            int first = 1;

            for (;;) {
                if (!first && handle_state == 0) {
                    break;
                }
                first = 0;

                uint32_t size = 12;
                _kernel_oserror *scan_err = XPDriver_MiscOp(2, enumRecord,
                                                            &size,
                                                            &handle_state,
                                                            &flags_state);
                if (scan_err) {
                    break;
                }
                if (size != 0) {
                    break;
                }

                uint32_t entry_flags = enumRecord->flags;
                if (entry_flags != PDriverMiscOp_PS_Font) {
                    continue;
                }

                const char* local = (const char *)(uintptr_t)enumRecord->riscosName;
                if (FontString(local).compareByNameEncodingMatrix(FontString(font_name)) != 0) {
                    continue;
                }

                match = (const char *)(uintptr_t)enumRecord->alienName;
                break;
            }

            ps_font_name = (match != nullptr) ? match : defaultfont;

            fonts.setMappedFont(font_handle, ps_font_name);
#if PSDebugFont
            (void)output_immstring("% Mapping font handle ", psWS);
            (void)output_numberspace((int32_t)font_handle, psWS);
            (void)output_immstring(" to ", psWS);
            (void)output_immstring(ps_font_name, psWS);
            (void)output_character('\n', psWS);
#endif

            uint32_t r2 = (uint32_t)(uintptr_t)NullString;
            uint32_t r3 = PDriverMiscOp_PS_DF;
            uint32_t r4 = 0;
            (void)XPDriver_MiscOp(0, (void *)ps_font_name, &r2, &r3, &r4);
        }

        err = output_character('/', psWS);
        if (err) {
            return err;
        }
        const char *p = ps_font_name;
        while ((unsigned char)*p >= 32) {
            unsigned char ch = (unsigned char)*p++;
            if (ch == '*') {
                continue;
            }
            err = output_character(ch, psWS);
            if (err) {
                return err;
            }
        }
        err = output_character(' ', psWS);
        if (err) {
            return err;
        }
        err = output_coordpair(size_x, size_y, psWS);
        if (err) {
            return err;
        }
        err = output_immstring("Fn\n", psWS);
        if (err) {
            return err;
        }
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

    uint32_t rgb = font_getfgrgb(jobWS);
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

#if PSDebugFont
    err = output_immstring("\n% fontpaint_flags = ", psWS);
    if (err) {
        return err;
    }
    err = output_numberspace((int32_t)flags, psWS);
    if (err) {
        return err;
    }
    err = output_character('\n', psWS);
    if (err) {
        return err;
    }
#endif

    if ((flags & FontPaintFlag_Matrix) != 0) {
        err = output_immstring("GS ", psWS);
        if (err) {
            return err;
        }

        const Draw::Matrix& m = fontPaint.m_matrix;
        err = output_coordpair(m.a.raw(), m.b.raw(), psWS);
        if (err) {
            return err;
        }
        err = output_coordpair(m.c.raw(), m.d.raw(), psWS);
        if (err) {
            return err;
        }
        int32_t tx = m.e.raw() << 8;
        int32_t ty = m.f.raw() << 8;
        err = output_coordpair(tx, ty, psWS);
        if (err) {
            return err;
        }

        int32_t start_x = x;
        int32_t start_y = y;
        if ((flags & FontPaintFlag_Reversed) != 0) {
            start_x = fontPaint.m_paintEndPosition.x();
            start_y = fontPaint.m_paintEndPosition.y();
        }
        err = output_coordpair(start_x, start_y, psWS);
        if (err) {
            return err;
        }

        err = output_immstring("T SDM\n", psWS);
        if (err) {
            return err;
        }
    }

    int32_t spaceaddX = fontPaint.m_adjustments.m_spaceAddX;
    int32_t spaceaddY = fontPaint.m_adjustments.m_spaceAddY;
    int32_t charaddX = fontPaint.m_adjustments.m_charAddX;
    int32_t charaddY = fontPaint.m_adjustments.m_charAddY;

    if ((spaceaddX | spaceaddY | charaddX | charaddY) != 0) {
        err = output_coordpair(spaceaddX, spaceaddY, psWS);
        if (err) {
            return err;
        }
#if PSAxisAlignedJustification
        if ((flags & FontPaintFlag_Matrix) != 0) {
            err = output_immstring("IT ", psWS);
            if (err) {
                return err;
            }
        }
#endif

        err = output_immstring("32 ", psWS);
        if (err) {
            return err;
        }

        err = output_coordpair(charaddX, charaddY, psWS);
        if (err) {
            return err;
        }
#if PSAxisAlignedJustification
        if ((flags & FontPaintFlag_Matrix) != 0) {
            err = output_immstring("IT ", psWS);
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
        err = output_coordpair(scan_x, scan_y, psWS);
        if (err) {
            return err;
        }

        int32_t ulpos = fontPaint.m_underlinePosition;
        int32_t ulthick = fontPaint.m_underlineThickness;
        if (ulthick != 0) {
            int32_t start_x = x;
            int32_t start_y = y;
            int32_t end_x = fontPaint.m_paintEndPosition.x();
            int32_t end_y = fontPaint.m_paintEndPosition.y();

            if ((flags & FontPaintFlag_Reversed) == 0) {
                end_x -= start_x;
                end_y -= start_y;
            } else {
                end_x = start_x - end_x;
                end_y = start_y - end_y;
            }

            int32_t ulpos_signed = (int32_t)((int8_t)ulpos);
            err = output_coordpair(end_x, end_y, psWS);
            if (err) {
                return err;
            }
#if PSAxisAlignedJustification
            if ((flags & FontPaintFlag_Matrix) != 0) {
                err = output_immstring("IT ", psWS);
                if (err) {
                    return err;
                }
            }
#endif

            err = output_coordpair(ulpos_signed, ulthick, psWS);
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
                start_x = fontPaint.m_paintEndPosition.x();
                start_y = fontPaint.m_paintEndPosition.y();
            }
        }
        err = output_coordpair(start_x, start_y, psWS);
        if (err) {
            return err;
        }

        if (ulthick != 0) {
            err = output_immstring("U", psWS);
            if (err) {
                return err;
            }
        }

        err = output_immstring("J", psWS);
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
        err = output_coordpair(scan_x, scan_y, psWS);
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
                start_x = fontPaint.m_paintEndPosition.x();
                start_y = fontPaint.m_paintEndPosition.y();
            }
        }
        err = output_coordpair(start_x, start_y, psWS);
        if (err) {
            return err;
        }

        int32_t ulpos = fontPaint.m_underlinePosition;
        int32_t ulthick = fontPaint.m_underlineThickness;
        if (ulthick != 0) {
            int32_t ulpos_signed = (int32_t)((int8_t)ulpos);
            err = output_coordpair(ulpos_signed, ulthick, psWS);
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
                err = output_coordpair(kern_x, kern_y, psWS);
                if (err) {
                    return err;
                }
            }

            err = output_immstring("U", psWS);
            if (err) {
                return err;
            }
        }
    }

    if ((flags & FontPaintFlag_Kern) != 0) {
        err = output_immstring("K", psWS);
        if (err) {
            return err;
        }
    }

    err = output_immstring("Tx\n", psWS);
    if (err) {
        return err;
    }

    if ((flags & FontPaintFlag_Matrix) != 0) {
        err = output_immstring("GR\n", psWS);
        if (err) {
            return err;
        }
    }

    return nullptr;
}

/* The string colour setting routines. */
_kernel_oserror *font_bg(uint32_t gcol,
                        CoreWS& ws)
{
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_bg\n", psWS);
    if (err) {
        return err;
    }
#else
    (void)psWS;
#endif

    jobWS.fontColours().current().setBackgroundGcol(gcol);
    return nullptr;
}

_kernel_oserror *font_fg(uint32_t gcol,
                        CoreWS& ws)
{
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("%! font_fg\n", psWS);
    if (err) {
        return err;
    }
#else
    (void)psWS;
#endif

    jobWS.fontColours().current().setForegroundGcol(gcol);
    return nullptr;
}

_kernel_oserror *font_absbg(uint32_t bbGGRR00,
                            CoreWS& ws)
{
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_absbg\n", psWS);
    if (err) {
        return err;
    }
#else
    (void)psWS;
#endif

    jobWS.fontColours().current().setBackgroundRgb(bbGGRR00);
    return nullptr;
}

_kernel_oserror *font_absfg(uint32_t bbGGRR00,
                            CoreWS& ws)
{
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_absfg\n", psWS);
    if (err) {
        return err;
    }
#else
    (void)psWS;
#endif

    jobWS.fontColours().current().setForegroundRgb(bbGGRR00);
    return nullptr;
}

_kernel_oserror *font_coloffset(int32_t offset,
                                CoreWS& ws)
{
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_coloffset\n", psWS);
    if (err) {
        return err;
    }
#else
    (void)psWS;
#endif

    jobWS.fontColours().current().setForegroundOffset(offset);
    return nullptr;
}

_kernel_oserror *font_savecolours(CoreWS& ws)
{
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
#if PSDebugFont
    _kernel_oserror *err = output_immstring("% font_savecolours\n", psWS);
    if (err) {
        return err;
    }
#else
    (void)psWS;
#endif

    jobWS.fontColours().save();
    return nullptr;
}

static _kernel_oserror *font_restorecolours(CoreWS& ws)
{
    JobWS& jobWS = (JobWS&)ws.currentws;
    PDriverWS& psWS = (PDriverWS&)ws;
    (void)psWS;

    jobWS.fontColours().restore();
    return nullptr;
}
