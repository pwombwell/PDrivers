#ifndef CORE_FONTPAINTSTATE_H
#define CORE_FONTPAINTSTATE_H

#include "PDriver.h"

#include "Constants.h"

#include "RLib/Draw.h"
#include "RLib/Geometry.h"
#include "RLib/Font.h"

struct FontPaintAdjustments
{
    bool hasAdjustments() const {
        return m_spaceAdd.dx == 0 && m_spaceAdd.dy == 0 &&
               m_charAdd.dx == 0 && m_charAdd.dy == 0;
    }

    Offset<OS::Millipoint> m_spaceAdd;
    Offset<OS::Millipoint> m_charAdd;
};

class FontPaintState
{
public:
    FontPaintState()
        : m_initialFont(0)
        , m_stringAddress(nullptr)
        , m_initialFlags(Font::PaintFlag_None)
        , m_startPosition(0, 0)
        , m_paintPosition(0, 0)
        , m_paintEndPosition(0, 0)
        , m_font(0)
        , m_flags(Font::PaintFlag_None)
        , m_underlinePosition(Base::Fixed<8>::fromRaw(0))
        , m_underlineThickness(Base::Fixed<8>::fromRaw(0))
        , m_adjustments()
        , m_ruboutStart(0)
        , m_ruboutEnd(0)
        , m_lastCharacter(0)
        , m_maxOffset(Font::Offset(0,0))
        , m_spaceCount(0)
        , m_initialMatrix(Font::PaintTransform::identity())
        , m_matrix(Font::PaintTransform::identity())
    {
        m_ruboutBox.set(0, 0, 0, 0);
    }

    void setPaintEndOffset(Font::Offset offset) {
        m_paintEndPosition = m_paintPosition + offset;;
    }

    void setCurrentFlagsFromMatrix() {
        if (m_matrix.isIdentity())
            m_flags = m_initialFlags;
        else // nocroft namespace bug
            m_flags = Font::PaintFlag(m_initialFlags | Font::PaintFlag_Matrix);
    }

    void clipRuboutEndToPaintEnd(Font::PaintFlag& initialFlags) {
        if (!(initialFlags & Font::PaintFlag_Rubout))
            return;

        OS::Millipoint ruboutEnd = m_ruboutBox.x1;
        OS::Millipoint paintEnd = m_paintEndPosition.x;
        if (ruboutEnd > paintEnd) {
            ruboutEnd = paintEnd;
            // initialFlags &= ~Font::PaintFlag_Rubout; // nocroft namespace bug
            initialFlags = Font::PaintFlag(initialFlags & ~Font::PaintFlag_Rubout);
        }

        m_ruboutEnd = ruboutEnd;
    }

    void finishPrintableChunk(Font::PaintFlag initialFlags) {
        m_initialFlags = initialFlags;
        m_paintPosition = m_paintEndPosition;
        m_ruboutStart = m_ruboutEnd;
    }

    void setAdjustments(const FontPaintAdjustments& adjustments) {
        m_adjustments = adjustments;
    }

    void setSpaceAdjustment(OS::Millipoint spaceAddX) {
        m_adjustments.m_spaceAdd.dx = spaceAddX;
        m_adjustments.m_spaceAdd.dy = 0;
        m_adjustments.m_charAdd.dx = 0;
        m_adjustments.m_charAdd.dy = 0;
    }

    void setRuboutBox(const Font::Rect& ruboutBox) {
        m_ruboutBox = ruboutBox;
    }

    void setRuboutBox(int32_t left, int32_t bottom, int32_t right, int32_t top) {
        m_ruboutBox.set(left, bottom, right, top);
    }

    void setScanResults(Font::Offset maxOffset, uint32_t spaceCount) {
        m_maxOffset = maxOffset;
        m_spaceCount = spaceCount;
    }

    void setInitialMatrix(const Font::PaintTransform* matrix) {
        if (matrix == nullptr)
            m_initialMatrix = Font::PaintTransform::identity();
        else
            m_initialMatrix = *matrix;
    }

    void setInitialState(FontHandle initialFont,
                         const uint8_t* stringAddress,
                         Font::PaintFlag initialFlags,
                         const Font::Point& startPosition)
    {
        m_initialFont = initialFont;
        m_stringAddress = stringAddress;
        m_initialFlags = initialFlags;
        m_startPosition = startPosition;
    }

    void beginPass() {
        m_font = m_initialFont;
        m_matrix = m_initialMatrix;
        m_underlinePosition = Base::Fixed<8>::fromRaw(0);
        m_underlineThickness = Base::Fixed<8>::fromRaw(0);
        m_paintPosition = m_startPosition;
        m_ruboutStart = m_ruboutBox.x0;
    }

    void setUnderline(Base::Fixed<8> position, Base::Fixed<8> thickness) {
        // Unit is 1/256th of the font size when underline was set.
        // Changing font does not change underline settings.
        m_underlinePosition = position;
        m_underlineThickness = thickness;
    }

    void setCurrentFont(FontHandle font) {
        m_font = font;
    }

    void setCurrentMatrix(const Font::PaintTransform& matrix) {
        m_matrix = matrix;
    }

    void setCurrentMatrix(const Draw::DimensionlessTransform& transform) {
        m_matrix = transform;
    }

    /* Font_Paint coordinates here are millipoints relative to the user's box. */
    FontHandle          m_initialFont;
    const uint8_t*      m_stringAddress;
    Font::PaintFlag     m_initialFlags;
    Font::Point         m_startPosition;

    Font::Point         m_paintPosition;
    Font::Point         m_paintEndPosition;

    FontHandle          m_font;
    Font::PaintFlag     m_flags;

    Base::Fixed<8>      m_underlinePosition;    // 1/256th of font size when specified.
    Base::Fixed<8>      m_underlineThickness;

    FontPaintAdjustments m_adjustments;

    Font::Rect          m_ruboutBox;            // Rubout box (if needed) in millipoints
    OS::Millipoint      m_ruboutStart;          // Start point of the current rubout section
    OS::Millipoint      m_ruboutEnd;            // End point of current rubout section

    int32_t             m_lastCharacter;        // Last character used
    Font::Offset        m_maxOffset;            // Maximum horiz/vert offset
    uint32_t            m_spaceCount;           // Number of spaces within the line

    Font::PaintTransform        m_initialMatrix;
    Font::PaintTransform        m_matrix;
};

#endif
