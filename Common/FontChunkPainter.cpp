#include "Core/PDriver.h"

#include "Common/FontChunkPainter.h"

#include "Core/Colour.h"
#include "Core/Job.h"
#include "Core/Workspace.h"

// `font_passstart`
MyError FontChunkPainter::startPass(uint32_t pass)
{
    if (pass == 1)
        m_renderer.resetCurrentFont();

    const FontPaintState& fontState(CoreWS::instance().fontPaint());

    // Revert to start of string font colours.
    m_colours.restore();

    // Return if this is the main pass.
    if (pass == 1)
        return nullptr;

    // Start the rubout at the left edge of the box.
    m_pendingRuboutRGB = getBackgroundRGB();
    m_pendingRuboutLeft = fontState.m_ruboutBox.x0;

    return nullptr;
}

// `font_passend`
MyError FontChunkPainter::endPass(uint32_t pass)
{
    if (pass != 2)
        return nullptr;

    const FontPaintState& fontState(CoreWS::instance().fontPaint());

    // Finish the rubout to the right edge of the box.
    return outputRubout(m_pendingRuboutRGB,
                        m_pendingRuboutLeft,
                        fontState.m_ruboutBox.x1);
}

/* Routines to get the correct RGB value for the foreground/background font colours. */
// `font_getfgrgb`
uint32_t FontChunkPainter::getForegroundRGB()
{
    const FontColourState& colours(m_colours.current());
    if (!colours.foregroundUsesGCOL())
        return colours.foregroundRGB();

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
    const FontPaintState& fontState(CoreWS::instance().fontPaint());
    Font::Rect box(fontState.m_ruboutBox);

    // Clip both edges to the requested rubout box.
    if (left < box.x0)  left = box.x0;
    if (left > box.x1)  left = box.x1;
    if (right < box.x0) right = box.x0;
    if (right > box.x1) right = box.x1;

    if (right <= left || box.y1 <= box.y0)
        return nullptr;

    box.x0 = left;
    box.x1 = right;

    return m_renderer.fillRect(box, bbGGRR00);
}

// `font_paintchunk`
MyError FontChunkPainter::paint(const uint8_t* chunk, size_t length,
                                const Geometry::Point<OS::Millipoint>& position,
                                uint32_t pass)
{
    MyError err;

    // During the rubout pass, accumulate a span until the background changes.
    if (pass == 2) {
        uint32_t newRGB = getBackgroundRGB();

        if (newRGB != m_pendingRuboutRGB) {
            if ((err = outputRubout(m_pendingRuboutRGB, m_pendingRuboutLeft, position.x)) != nullptr)
                return err;

            m_pendingRuboutRGB = newRGB;
            m_pendingRuboutLeft = position.x;
        }

        return nullptr;
    }

    const FontPaintState& fontState(CoreWS::instance().fontPaint());
    FontHandle fontHandle = fontState.m_font; // `fontpaint_font`

    if (m_renderer.changeFont(fontHandle)) {
        Font::ReadDefn defn;
        if ((err = defn.init(fontHandle)) != nullptr)
            return err;
        if ((err = m_renderer.selectFont(fontHandle, defn)) != nullptr)
            return err;
    }

    FontChunkPaint paint(chunk, length, position, fontState);

    return m_renderer.paintText(paint, getForegroundRGB());
}
