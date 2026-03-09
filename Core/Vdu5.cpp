#include "PDriver.h"
#include "Vdu5.h"

#include "Device.h"
#include "Job.h"
#include "Workspace.h"

void Vdu5State::init(uint8_t& cursorControl)
{
    m_charSize.x = 16;
    m_charSize.y = 32;
    m_charSpacing.x = 16;
    m_charSpacing.y = 32;
    cursorControl = 0x40u;
    adjustAdvances(cursorControl);
}

void Vdu5State::adjustAdvances(uint8_t cursorControl)
{
    int32_t x = m_charSpacing.x.raw();
    int32_t y = m_charSpacing.y.raw();

    if ((cursorControl & 0x02u) != 0u) {
        x = -x;
    }
    if ((cursorControl & 0x04u) == 0u) {
        y = -y;
    }

    int32_t lineX = x;
    int32_t lineY = y;

    if ((cursorControl & 0x08u) == 0u) {
        y = 0;
        lineX = 0;
    } else {
        x = 0;
        lineY = 0;
    }

    int32_t autoX = x;
    int32_t autoY = y;
    if ((cursorControl & 0x20u) != 0u) {
        autoX = 0;
        autoY = 0;
    }

    m_charAdvance.x = x;
    m_charAdvance.y = y;
    m_lineAdvance.x = lineX;
    m_lineAdvance.y = lineY;
    m_autoAdvance.x = autoX;
    m_autoAdvance.y = autoY;
}

int32_t Vdu5State::horizontalCharOrigin(const IntRect& graphicsWindow,
                                        uint8_t cursorControl) const
{
    if ((cursorControl & 0x02u) == 0u) {
        return graphicsWindow.x0;
    }
    return graphicsWindow.x1 - m_charSize.x.raw();
}

int32_t Vdu5State::verticalCharOrigin(const IntRect& graphicsWindow,
                                      const ScreenVars& screenVars,
                                      uint8_t cursorControl) const
{
    int32_t pixel = 1;
    pixel <<= screenVars.curryeig;
    if ((cursorControl & 0x04u) == 0u) {
        return graphicsWindow.y1 - pixel;
    }
    return graphicsWindow.y0 - pixel + m_charSize.y.raw();
}

_kernel_oserror *initvdu5info(CoreWS& ws)
{
    _kernel_oserror *err = vdu5_flush(ws);
    if (err) {
        return err;
    }

    CoreJobWS* jobWS = ws.currentws;
    jobWS->vdu5().init(jobWS->cursorcontrol);
    return nullptr;
}

void adjustvdu5advances(CoreJobWS* coreJobWS)
{
    coreJobWS->vdu5().adjustAdvances(coreJobWS->cursorcontrol);
}
