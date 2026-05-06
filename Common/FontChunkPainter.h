#ifndef COMMON_FONTCHUNKPAINTER_H
#define COMMON_FONTCHUNKPAINTER_H

#include "Common/FontColours.h"

#include "Core/FontPaintState.h"

#include "RLib/Geometry/Point.h"
#include "RLib/OS.h"
#include "RLibX/Font.h"
#include "RLibX/Font/ReadDefn.h"
#include "RLibX/OS.h"

class CoreJobWS;

class FontChunkPaint
{
public:
    FontChunkPaint(const uint8_t* chunk,
                   size_t length,
                   const Geometry::Point<OS::Millipoint>& position,
                   const FontPaintState& state)
        : m_chunk(chunk)
        , m_length(length)
        , m_position(position)
        , m_state(state)
    {
    }

    const uint8_t* chunk() const { return m_chunk; }
    size_t length() const { return m_length; }
    const Font::Point& position() const { return m_position; }
    const FontPaintState& state() const { return m_state; }

private:
    const uint8_t*          m_chunk;
    size_t                  m_length;
    const Font::Point&      m_position;
    const FontPaintState&   m_state;
};

class FontChunkRenderer
{
public:
    virtual void resetCurrentFont() = 0;
    virtual bool changeFont(FontHandle font) = 0;
    virtual MyError selectFont(FontHandle font, const Font::ReadDefn& defn) = 0;
    virtual MyError fillRect(const Font::Rect& rect, uint32_t bbGGRR00) = 0;
    virtual MyError paintText(const FontChunkPaint& paint, uint32_t bbGGRR00) = 0;
};

class FontChunkPainter
{
public:
    FontChunkPainter(FontChunkRenderer& renderer, CoreJobWS& job)
        : m_renderer(renderer)
        , m_job(job)
    {
    }

    // `font_passstart`
    MyError startPass(uint32_t pass);

    // `font_passend`
    MyError endPass(uint32_t pass);

    // `font_paintchunk`
    MyError paint(const uint8_t* chunk, size_t length,
                  const Geometry::Point<OS::Millipoint>& position,
                  uint32_t pass);

    FontColourContext& colours() { return m_colours; }
    FontColourState& currentColourState() { return m_colours.current(); }

private:
    uint32_t getForegroundRGB();
    uint32_t getBackgroundRGB();

    MyError outputRubout(uint32_t bbGGRR00,
                         OS::Millipoint left,
                         OS::Millipoint right);

private:
    FontChunkRenderer&  m_renderer;
    CoreJobWS&          m_job;

    FontColourContext   m_colours;

    uint32_t            m_pendingRuboutRGB;
    OS::Millipoint      m_pendingRuboutLeft;
};

#endif
