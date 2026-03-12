#include "PDriver.h"
#include "Intercept.h"

#include "Device.h"
#include "Job.h"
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

void broadcast_vdu5_changed(CoreWS& ws, uint32_t code)
{
    uint32_t savedHandle = ws.currenthandle;
    CoreJobWS* savedWs = ws.currentws;
    CoreJobWS* jobWS = ws.printjoblist;

    while (jobWS != nullptr) {
        ws.currentws = jobWS;
        ws.currenthandle = jobWS->jobhandle;
        vdu5_changed(ws, code);
        jobWS = jobWS->joblink;
    }

    ws.currenthandle = savedHandle;
    ws.currentws = savedWs;
}
