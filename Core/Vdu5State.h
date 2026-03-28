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
    OS::Point m_charSize;
    OS::Point m_charSpacing;
    OS::Point m_charAdvance;
    OS::Point m_lineAdvance;
    OS::Point m_autoAdvance;
};

#endif
