#ifndef INTERCEPT_H
#define INTERCEPT_H

#include "Workspace.h"

class AutoPassthrough {
public:
    AutoPassthrough(CoreWS& ws, Passthrough type) : m_ws(ws)
{
        m_start = (Passthrough)ws.passthrough; // can't be enum currently
        ws.passthrough |= type;
    }
    ~AutoPassthrough() { m_ws.passthrough = m_start; }

private:
    CoreWS&     m_ws;
    Passthrough m_start;
};

_kernel_oserror* adjustintercept(CoreWS& ws);
_kernel_oserror* changeintercept(CoreWS& ws, uint32_t intercept);
void initintercept(CoreWS& ws);
_kernel_oserror* claimMonitorOutput(CoreWS& ws);
_kernel_oserror* releaseMonitorOutput(CoreWS& ws);

#endif
