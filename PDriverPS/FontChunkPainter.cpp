#include "FontChunkPainter.h"

#include "Colour.h"
#include "JobWS.h"

#include "Core/Colour.h"
#include "Core/Device.h"
#include "Core/FontPaintState.h"
#include "Core/Workspace.h"

#include "RLibX/Font/ReadDefn.h"

// `font_passstart`
MyError FontChunkPainter::startPass(uint32_t pass)
{
#if PSDebugFont
    MyError err;
    if ((err = job.output().str("% font_passstart\n")) != nullptr)
        return err;
#endif

#if !PSTextSpeedUps
    if (pass == 1)
        currentPSfont = 0xffffffffu;
#endif

    const FontPaintState& fontState(CoreWS::instance().fontPaint());

    // Revert to start of string font colours.
    m_colours.restore();

    // Return if this is the main pass.
    if (pass == 1)
        return nullptr;

    pendingrubout_rgb = getBackgroundRGB();
    pendingrubout_left = fontState.m_ruboutBox.x0;

    return nullptr;
}

// `font_passend`
MyError FontChunkPainter::endPass(uint32_t pass)
{
    if (pass != 2)
        return nullptr;

#if PSDebugFont
    MyError err = m_job.output().str("% font_passend\n");
    if (err)
        return err;
#endif

    const FontPaintState& fontState(CoreWS::instance().fontPaint());
    OS::Millipoint right = fontState.m_ruboutBox.x1;

    return outputRubout(pendingrubout_rgb, pendingrubout_left, right);
}

/* Routines to get the correct RGB value for the foreground/background font colours. */
// `font_getfgrgb`
uint32_t FontChunkPainter::getForegroundRGB()
{
    const FontColourState& colours(m_colours.current());
    if (!colours.foregroundUsesGCOL()) {
        return colours.foregroundRGB();
    }

    uint32_t gcol = colours.foregroundGCOLWithOffset();
    return gcol_lookup(gcol << 8, m_job);
}

// `font_getbgrgb`
uint32_t FontChunkPainter::getBackgroundRGB()
{
    const FontColourState& colours(m_colours.current());
    if (!colours.backgroundUsesGCOL())
        return colours.backgroundRGB();

    uint32_t gcol = colours.backgroundGCOL();

    return gcol_lookup(gcol << 8, m_job);
}

// `font_dorubout` - Print a chunk of rubout box.
MyError FontChunkPainter::outputRubout(uint32_t bbGGRR00,
                                       OS::Millipoint left,
                                       OS::Millipoint right)
{
    MyError err;

    Output& output(m_job.output());
    const FontPaintState& fontState(CoreWS::instance().fontPaint());
    Font::Rect box(fontState.m_ruboutBox);

    if (left < box.x0)  left = box.x0;
    if (left > box.x1)  left = box.x1;
    if (right < box.x0) right = box.x0;
    if (right > box.x1) right = box.x1;

    if (right <= left || box.y1 <= box.y0)
        return nullptr;

    if ((err = colour_setrealrgb(bbGGRR00, m_job)) != nullptr)
        return err;
#if PSCoordSpeedUps
    if ((err = colour_ensure(m_job)) != nullptr)
        return err;
#endif

    if ((err = output.writeCoordPair(left, box.y0)) != nullptr)
        return err;
    if ((err = output.writeCoordPair(right, box.y1)) != nullptr)
        return err;

    return output.str("Bx fill\n");
}

// `font_paintchunk_text` (after not jumping to `font_paintchunk_fontunchanged`)
MyError FontChunkPainter::fontChanged()
{
    MyError err;
    Output& output(m_job.output());
    Font::ReadDefn defn;

    // Read font definition; needed to get size even if the font is in fontmapping
    const FontPaintState& fontState(CoreWS::instance().fontPaint());
    if ((err = defn.init(fontState.m_font)) != nullptr)
        return err;

    // See if we know about this font handle already
    PS::Document& doc(m_job.document());
    PrinterFontMapping& mapping(doc.fonts().fontMapping());

    PrinterFontResolution resolution = mapping.resolveForHandle(fontState.m_font,
                                                                defn.getIdentifier(),
                                                                doc.verbose(),
                                                                m_job.jobfontlist,
                                                                FontBlockWord(PDriverMiscOp_PS_Font),
                                                                FontBlockWord(PDriverMiscOp_PS_DF));

#if PSDebugFont
    if (resolution.fromCache()) {
        (void)output.str("% Font handle ");
        (void)output.str((int32_t)font_handle);
        (void)output.str(" maps to ");
        (void)output.str(resolution.name());
        (void)output.str('\n');
    }
    if (resolution.wasDeclared()) {
        (void)output.str("% Mapping font handle ");
        (void)output.str((int32_t)font_handle);
        (void)output.str(" to ");
        (void)output.str(resolution.name());
        (void)output.str('\n');
    }
#endif

    if ((err = output.str('/')) != nullptr)
        return err;

    const char* p = resolution.name();
    while ((uint8_t)*p >= 32) {
        char c = *p++;
        if (c == '*')
            continue;

        if ((err = output.str(c)) != nullptr)
            return err;
    }
    if ((err = output.str(' ')) != nullptr)
        return err;
    if ((err = output.writeCoordPair(defn.pointsX(), defn.pointsY())) != nullptr)
        return err;

    return output.str("Fn\n");
}

// `font_paintchunk_NoMatrixToSend` - justifying case
MyError FontChunkPainter::justifying(const uint8_t* chunk, size_t length,
                                     const Font::Point& position)
{
    MyError err;
    Output& output(m_job.output());
    const FontPaintState& fontState(CoreWS::instance().fontPaint());
    const Font::PaintFlag flags = fontState.m_flags;

    const Font::Offset& spaceAdd = fontState.m_adjustments.m_spaceAdd;
    const Font::Offset& charAdd = fontState.m_adjustments.m_charAdd;

    if ((err = output.writeCoordPair(spaceAdd)) != nullptr)
        return err;
#if PSAxisAlignedJustification
    if ((flags & Font::PaintFlag_Matrix) != 0) {
        if ((err = output.str("IT ")) != nullptr)
            return err;
    }
#endif

    if ((err = output.str("32 ")) != nullptr)
        return err;

    if ((err = output.writeCoordPair(charAdd)) != nullptr)
        return err;
#if PSAxisAlignedJustification
    if ((flags & Font::PaintFlag_Matrix) != 0) {
        if ((err = output.str("IT ")) != nullptr)
            return err;
    }
#endif

    Font::Offset scanOffset(BigNum, BigNum);
    if ((err = Font::scanString(fontState.m_font, chunk, length, scanOffset)) != nullptr)
        return err;
    if ((err = output.writeCoordPair(scanOffset)) != nullptr)
        return err;

    int32_t ulpos = fontState.m_underlinePosition.raw();
    int32_t ulthick = fontState.m_underlineThickness.raw();
    if (ulthick != 0) {
        Font::Point start = position;
        Font::Point end = fontState.m_paintEndPosition;
        Font::Offset underlineOffset;

        if ((flags & Font::PaintFlag_Reversed) == 0) {
            underlineOffset = end - start;
        } else {
            underlineOffset = start - end;
        }

        int32_t ulpos_signed = (int32_t)((int8_t)ulpos);
        if ((err = output.writeCoordPair(underlineOffset)) != nullptr)
            return err;
#if PSAxisAlignedJustification
        if ((flags & Font::PaintFlag_Matrix) != 0) {
            if ((err = output.str("IT ")) != nullptr)
                return err;
        }
#endif

        if ((err = output.writeCoordPair(ulpos_signed, ulthick)) != nullptr)
            return err;
    }

    Point<OS::Millipoint> start;
    if ((flags & Font::PaintFlag_Matrix) == 0) {
        if ((flags & Font::PaintFlag_Reversed) == 0)
            start = position;
        else
            start = fontState.m_paintEndPosition;
    }
    if ((err = output.writeCoordPair(start)) != nullptr)
        return err;

    if (ulthick != 0) {
        if ((err = output.str("U")) != nullptr)
            return err;
    }

    if ((err = output.str("J")) != nullptr)
        return err;

    return nullptr;
}

// `font_paintchunk_notjustifying`
MyError FontChunkPainter::notJustifying(const uint8_t* chunk, size_t length,
                                        const Font::Point& position)
{
    MyError err;
    Output& output(m_job.output());
    const FontPaintState& fontState(CoreWS::instance().fontPaint());
    const Font::PaintFlag flags = fontState.m_flags;

    Font::Offset scanOffset(BigNum, BigNum);
    if ((err = Font::scanString(fontState.m_font, chunk, length, scanOffset)) != nullptr)
        return err;
    if ((err = output.writeCoordPair(scanOffset)) != nullptr)
        return err;

    Font::Point start;
    if ((flags & Font::PaintFlag_Matrix) == 0) {
        if ((flags & Font::PaintFlag_Reversed) == 0)
            start = position;
        else
            start = fontState.m_paintEndPosition;
    }

    if ((err = output.writeCoordPair(start)) != nullptr)
        return err;

    int32_t ulpos = fontState.m_underlinePosition.raw();
    int32_t ulthick = fontState.m_underlineThickness.raw();
    if (ulthick != 0) {
        int32_t ulpos_signed = (int32_t)((int8_t)ulpos);
        if ((err = output.writeCoordPair(ulpos_signed, ulthick)) != nullptr)
            return err;

        if ((flags & Font::PaintFlag_Kern) != 0) {
            Font::Offset kernOffset(BigNum, BigNum);
            if ((err = Font::scanStringWithKerning(fontState.m_font, chunk, length, kernOffset)) != nullptr)
                return err;
            if ((err = output.writeCoordPair(kernOffset)) != nullptr)
                return err;
        }

        if ((err = output.str("U")) != nullptr)
            return err;
    }

    return nullptr;
}


// `font_paintchunk`
MyError FontChunkPainter::paint(const uint8_t *chunk, size_t length,
                                const Geometry::Point<OS::Millipoint>& position,
                                uint32_t pass)
{
    MyError err;
    Output& output(m_job.output());

#if PSDebugFont
    if ((err = output.str("% font_paintchunk\n")) != nullptr)
        return err;
#endif

    if (pass == 2) {
        uint32_t new_rgb = getBackgroundRGB();

        if (new_rgb != pendingrubout_rgb) {
            if ((err = outputRubout(pendingrubout_rgb, pendingrubout_left, position.x)) != nullptr)
                return err;

            pendingrubout_rgb = new_rgb;
            pendingrubout_left = position.x;
        }

        return nullptr;
    }

    const FontPaintState& fontState(CoreWS::instance().fontPaint());
    FontHandle fontHandle = fontState.m_font; // `fontpaint_font`
    bool fontHasChanged = false;

#if PSTextSpeedUps
    // Are we out of step with the PostScript font? If so, we want to
    // update PostScript.
    GraphicsContext& ctx(m_job.m_context.current());
    if (ctx.m_font != fontHandle) {
        ctx.m_font = fontHandle;
        fontHasChanged = true;
    }
#else
    if (currentPSfont != fontHandle) {
        currentPSfont = fontHandle;
        fontHasChanged = true;
    }
#endif

    if (fontHasChanged) {
        if ((err = fontChanged()) != nullptr)
            return err;
    }

    // `font_paintchunk_fontunchanged`
    const Font::PaintFlag flags = fontState.m_flags;

    if ((flags & Font::PaintFlag_Reversed) != 0) {
        err = output.psStringBackwards(chunk, length);
    } else {
        err = output.psString(chunk, length);
    }
    if (err)
        return err;

    uint32_t rgb = getForegroundRGB();
    if ((err = colour_setrealrgb(rgb, m_job)) != nullptr)
        return err;
#if PSCoordSpeedUps
    if ((err = colour_ensure(m_job)) != nullptr)
        return err;
#endif

#if PSDebugFont
    if ((err = output.str("\n% fontpaint_flags = ")) != nullptr)
        return err;
    if ((err = output.num(flags)) != nullptr)
        return err;
    if ((err = output.str('\n')) != nullptr)
        return err;
#endif

    if ((flags & Font::PaintFlag_Matrix) != 0) {
        if ((err = outputMatrix()) != nullptr)
            return err;
    }

    // `font_paintchunk_NoMatrixToSend`

    if (fontState.m_adjustments.hasAdjustments()) {
        if ((err = justifying(chunk, length, position)) != nullptr)
            return err;
    } else {
        if ((err = notJustifying(chunk, length, position)) != nullptr)
            return err;
    }

    if (!!(flags & Font::PaintFlag_Kern)) {
        if ((err = output.str("K")) != nullptr)
            return err;
    }

    if ((err = output.str("Tx\n")) != nullptr)
        return err;

    if ((flags & Font::PaintFlag_Matrix) != 0) {
        if ((err = output.str("GR\n")) != nullptr)
            return err;
    }

    return nullptr;
}

MyError FontChunkPainter::outputMatrix()
{
    MyError err;
    Output& output(m_job.output());
    const FontPaintState& fontState(CoreWS::instance().fontPaint());
    const Font::PaintFlag flags = fontState.m_flags;

    if ((err = output.str("GS ")) != nullptr)
        return err;

    const Draw::Matrix& m = fontState.m_matrix;
    if ((err = output.writeCoordPair(m.a.raw(), m.b.raw())) != nullptr)
        return err;
    if ((err = output.writeCoordPair(m.c.raw(), m.d.raw())) != nullptr)
        return err;

    // since the SDM operator is organised for Draw-style transformations, it divides
    // the translational part by 256 - this is *not* required for the font transformation,
    // so is countered here (easier than defining font-specific version of SDM in prologue)
    int32_t tx = m.e.raw() << 8;
    int32_t ty = m.f.raw() << 8;
    if ((err = output.writeCoordPair(tx, ty)) != nullptr)
        return err;

    Point<OS::Millipoint> start;
    if ((flags & Font::PaintFlag_Reversed) != 0)
        start = fontState.m_paintEndPosition;

    if ((err = output.writeCoordPair(start)) != nullptr)
        return err;

    return output.str("T SDM\n");
}
