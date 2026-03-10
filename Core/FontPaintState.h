#ifndef CORE_FONTPAINTSTATE_H
#define CORE_FONTPAINTSTATE_H

#include "PDriver.h"

#include "RLib/Draw.h"
#include "RLib/Geometry.h"

class FontPaintPoint
{
public:
    FontPaintPoint() : m_x(0), m_y(0) {}
    FontPaintPoint(int32_t x, int32_t y) : m_x(x), m_y(y) {}

    int32_t x() const { return m_x; }
    int32_t y() const { return m_y; }

    void set(int32_t x, int32_t y)
    {
        m_x = x;
        m_y = y;
    }

    void offsetBy(int32_t dx, int32_t dy)
    {
        m_x += dx;
        m_y += dy;
    }

private:
    int32_t m_x;
    int32_t m_y;
};

class FontPaintAdjustments
{
public:
    FontPaintAdjustments()
        : m_spaceAddX(0)
        , m_spaceAddY(0)
        , m_charAddX(0)
        , m_charAddY(0)
    {}

    void clear()
    {
        m_spaceAddX = 0;
        m_spaceAddY = 0;
        m_charAddX = 0;
        m_charAddY = 0;
    }

    void copyTo(int32_t* coordBlock) const
    {
        coordBlock[0] = m_spaceAddX;
        coordBlock[1] = m_spaceAddY;
        coordBlock[2] = m_charAddX;
        coordBlock[3] = m_charAddY;
    }

    int32_t m_spaceAddX;
    int32_t m_spaceAddY;
    int32_t m_charAddX;
    int32_t m_charAddY;
};

class FontPaintState
{
public:
    FontPaintState()
        : m_initialFont(0)
        , m_stringAddress(nullptr)
        , m_initialFlags(0)
        , m_startPosition()
        , m_paintPosition()
        , m_paintEndPosition()
        , m_font(0)
        , m_flags(0)
        , m_underlinePosition(0)
        , m_underlineThickness(0)
        , m_adjustments()
        , m_ruboutStart(0)
        , m_ruboutEnd(0)
        , m_lastCharacter(0)
        , m_maxHorizontalOffset(0)
        , m_maxVerticalOffset(0)
        , m_spaceCount(0)
        , m_initialMatrix(Draw::Matrix::identity())
        , m_matrix(Draw::Matrix::identity())
    {
        m_ruboutBox.set(0, 0, 0, 0);
    }

    /* Font_Paint coordinates here are millipoints relative to the user's box. */
    FontHandle          m_initialFont;
    const uint8_t*      m_stringAddress;
    uint32_t            m_initialFlags;
    FontPaintPoint      m_startPosition;

    FontPaintPoint      m_paintPosition;
    FontPaintPoint      m_paintEndPosition;

    FontHandle          m_font;
    uint32_t            m_flags;

    int32_t             m_underlinePosition;
    int32_t             m_underlineThickness;

    FontPaintAdjustments m_adjustments;
    IntRect             m_ruboutBox;            // Rubout box (if needed) in millipoints

    int32_t             m_ruboutStart;          // Start point of the current rubout section
    int32_t             m_ruboutEnd;            // End point of current rubout section

    int32_t             m_lastCharacter;        // Last character used
    int32_t             m_maxHorizontalOffset;  // Maximum horizontal offset
    int32_t             m_maxVerticalOffset;    // Maximum veritcal offset
    int32_t             m_spaceCount;           // Number of spaces within the line

    Draw::Matrix        m_initialMatrix;
    Draw::Matrix        m_matrix;
};

#endif
