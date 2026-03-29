#ifndef CORE_VDU5STATE_H
#define CORE_VDU5STATE_H

#include <stddef.h>
#include <stdint.h>

#include "RLib/Geometry/Rect.h"

class ScreenVars;

using riscos::Geometry::IntRect;

class Vdu5State
{
public:
    void init(uint8_t& cursorControl);
    void adjustAdvances(uint8_t cursorControl);

    int32_t horizontalCharOrigin(const IntRect& graphicsWindow,
                                 uint8_t cursorControl) const;
    int32_t verticalCharOrigin(const IntRect& graphicsWindow,
                               const ScreenVars& screenVars,
                               uint8_t cursorControl) const;

    const Point<OS::Unit>& charSize() const { return m_charSize; }
    Point<OS::Unit>& charSize() { return m_charSize; }

    const Point<OS::Unit>& charSpacing() const { return m_charSpacing; }
    Point<OS::Unit>& charSpacing() { return m_charSpacing; }

    const Point<OS::Unit>& charAdvance() const { return m_charAdvance; }
    Point<OS::Unit>& charAdvance() { return m_charAdvance; }

    const Point<OS::Unit>& lineAdvance() const { return m_lineAdvance; }
    Point<OS::Unit>& lineAdvance() { return m_lineAdvance; }

    const Point<OS::Unit>& autoAdvance() const { return m_autoAdvance; }
    Point<OS::Unit>& autoAdvance() { return m_autoAdvance; }

private:
    // The current VDU 5 character size and spacing, in OS units
    Point<OS::Unit> m_charSize;
    Point<OS::Unit> m_charSpacing;

    // The amounts one is currently supposed to move by to advance one VDU 5
    // character position and one VDU 5 character line. Each of these differs from
    // 'vdu5charspace' in that one component is zero and the other may be negated,
    // depending on the setting of 'cursorcontrol'.
    Point<OS::Unit> m_charAdvance;

    // The amount one is currently supposed to move by to advance one VDU 5 line.
    Point<OS::Unit> m_lineAdvance;

    // The amount one is currently automatically supposed to advance by after
    // printing a VDU 5 character. Differs from 'vdu5charadvance' in that both
    // components are zero if bit 5 of 'cursorcontrol' is set.
    Point<OS::Unit> m_autoAdvance;
};

#endif
