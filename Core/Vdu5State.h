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

    const OS::Point& charSize() const { return m_charSize; }
    OS::Point& charSize() { return m_charSize; }

    const OS::Point& charSpacing() const { return m_charSpacing; }
    OS::Point& charSpacing() { return m_charSpacing; }

    const OS::Point& charAdvance() const { return m_charAdvance; }
    OS::Point& charAdvance() { return m_charAdvance; }

    const OS::Point& lineAdvance() const { return m_lineAdvance; }
    OS::Point& lineAdvance() { return m_lineAdvance; }

    const OS::Point& autoAdvance() const { return m_autoAdvance; }
    OS::Point& autoAdvance() { return m_autoAdvance; }

private:
    // The current VDU 5 character size and spacing, in OS units
    OS::Point m_charSize;
    OS::Point m_charSpacing;

    // The amounts one is currently supposed to move by to advance one VDU 5
    // character position and one VDU 5 character line. Each of these differs from
    // 'vdu5charspace' in that one component is zero and the other may be negated,
    // depending on the setting of 'cursorcontrol'.
    OS::Point m_charAdvance;

    // The amount one is currently supposed to move by to advance one VDU 5 line.
    OS::Point m_lineAdvance;

    // The amount one is currently automatically supposed to advance by after
    // printing a VDU 5 character. Differs from 'vdu5charadvance' in that both
    // components are zero if bit 5 of 'cursorcontrol' is set.
    OS::Point m_autoAdvance;
};

#endif
