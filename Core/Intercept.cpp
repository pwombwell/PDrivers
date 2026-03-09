#include "PDriver.h"
#include "Intercept.h"

#include "Workspace.h"

#if 0
class AutoPassthrough {
    AutoPassthrough(CoreWS& ws, Passthrough type) : m_ws(ws)
{
        m_start = ws.passthrough;
        ws.passthrough |= type;
    }
    ~AutoPassthrough() { ws.passthrough = m_start; }

#endif