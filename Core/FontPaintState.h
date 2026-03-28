#ifndef CORE_FONTPAINTSTATE_H
#define CORE_FONTPAINTSTATE_H

#include "PDriver.h"

#include "Constants.h"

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

    void setPaintEndOffset(int32_t dx, int32_t dy)
    {
        m_paintEndPosition.set(m_paintPosition.x() + dx,
                               m_paintPosition.y() + dy);
    }

    void setCurrentFlagsFromMatrix()
    {
        if (m_matrix.isIdentity()) {
            m_flags = m_initialFlags;
        } else {
            m_flags = m_initialFlags | FontPaintFlag_Matrix;
        }
    }

    void clipRuboutEndToPaintEnd(uint32_t& initialFlags)
    {
        if ((initialFlags & FontPaintFlag_Rubout) == 0)
            return;

        int32_t ruboutEnd = m_ruboutBox.x1;
        int32_t paintEnd = m_paintEndPosition.x();
        if (ruboutEnd > paintEnd) {
            ruboutEnd = paintEnd;
            initialFlags &= ~FontPaintFlag_Rubout;
        }

        m_ruboutEnd = ruboutEnd;
    }

    void finishPrintableChunk(uint32_t initialFlags)
    {
        m_initialFlags = initialFlags;
        m_paintPosition = m_paintEndPosition;
        m_ruboutStart = m_ruboutEnd;
    }

    void clearAdjustments()
    {
        m_adjustments.clear();
    }

    void setAdjustments(const FontPaintAdjustments& adjustments)
    {
        m_adjustments = adjustments;
    }

    void setSpaceAdjustment(int32_t spaceAddX)
    {
        m_adjustments.m_spaceAddX = spaceAddX;
    }

    void setRuboutBox(const Geometry::IntRect& ruboutBox)
    {
        m_ruboutBox = ruboutBox;
    }

    void setRuboutBox(int32_t left, int32_t bottom, int32_t right, int32_t top)
    {
        m_ruboutBox.set(left, bottom, right, top);
    }

    void setScanResults(int32_t maxHorizontalOffset,
                        int32_t maxVerticalOffset,
                        uint32_t spaceCount)
    {
        m_maxHorizontalOffset = maxHorizontalOffset;
        m_maxVerticalOffset = maxVerticalOffset;
        m_spaceCount = (int32_t)spaceCount;
    }

    void setInitialMatrix(const int32_t* rawMatrix)
    {
        if (rawMatrix == nullptr) {
            m_initialMatrix.setIdentity();
        } else {
            m_initialMatrix = Draw::Matrix::fromRaw6(rawMatrix);
        }
    }

    void setInitialState(FontHandle initialFont,
                         const uint8_t* stringAddress,
                         uint32_t initialFlags,
                         int32_t x,
                         int32_t y)
    {
        m_initialFont = initialFont;
        m_stringAddress = stringAddress;
        m_initialFlags = initialFlags;
        m_startPosition.set(x, y);
    }

    void offsetRuboutBox(int32_t dx, int32_t dy)
    {
        m_ruboutBox.offsetBy(dx, dy);
    }

    void beginPass()
    {
        m_font = m_initialFont;
        m_matrix = m_initialMatrix;
        m_underlinePosition = 0;
        m_underlineThickness = 0;
        m_paintPosition = m_startPosition;
        m_ruboutStart = m_ruboutBox.x0;
    }

    void applyMovement(int32_t dx, int32_t dy)
    {
        m_paintPosition.offsetBy(dx, dy);
    }

    void setUnderline(int32_t position, int32_t thickness)
    {
        m_underlinePosition = position;
        m_underlineThickness = thickness;
    }

    void setCurrentFont(FontHandle font)
    {
        m_font = font;
    }

    void setCurrentMatrix(const Draw::Matrix& matrix)
    {
        m_matrix = matrix;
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
    Geometry::IntRect   m_ruboutBox;            // Rubout box (if needed) in millipoints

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
