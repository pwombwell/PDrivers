#ifndef PS_FONT_CHUNK_PAINTER_H
#define PS_FONT_CHUNK_PAINTER_H

#include "Common/FontColours.h"

#include "RLib/OS.h"
#include "RLib/Geometry/Point.h"
#include "RLibX/OS.h"
#include "RLibX/Font.h"

class JobWS;
class FontPaintState;

class FontChunkPainter {
public:
    FontChunkPainter(JobWS& job)
        : m_job(job)
    {}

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
    // `font_getfgrgb`
    uint32_t getForegroundRGB();
    // `font_getbgrgb`
    uint32_t getBackgroundRGB();

    // `font_dorubout` - Print a chunk of rubout box.
    MyError outputRubout(uint32_t bbGGRR00,
                         OS::Millipoint left,
                         OS::Millipoint right);

    MyError outputMatrix();

    MyError fontChanged();
    MyError justifying(const uint8_t* chunk, size_t length,
                       const Font::Point& position);

    MyError notJustifying(const uint8_t* chunk, size_t length,
                          const Font::Point& position);

private:
    JobWS&                  m_job;

    FontColourContext       m_colours;

#if !PSTextSpeedUps
    FontHandle currentPSfont;           // `currentPSfont`
#endif

    uint32_t pendingrubout_rgb;         // `pendingrubout_rgb`
    OS::Millipoint pendingrubout_left;  // `pendingrubout_left`
};

#endif
