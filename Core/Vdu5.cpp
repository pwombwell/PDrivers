#include "PDriver.h"
#include "Vdu5.h"

#include "Device.h"
#include "Job.h"
#include "Workspace.h"

_kernel_oserror *initvdu5info(CoreWS& ws)
{
    _kernel_oserror *err = vdu5_flush(ws);
    if (err) {
        return err;
    }

    CoreJobWS* jobWS = ws.currentws;
    jobWS->vdu5charsize[0] = 16;
    jobWS->vdu5charsize[1] = 32;
    jobWS->vdu5charspace[0] = 16;
    jobWS->vdu5charspace[1] = 32;
    jobWS->cursorcontrol = 0x40u;

    adjustvdu5advances(jobWS);
    return nullptr;
}

void adjustvdu5advances(CoreJobWS& jobWS)
{
    int32_t x = jobWS.vdu5charspace[0];
    int32_t y = jobWS.vdu5charspace[1];
    uint8_t cursorcontrol = jobWS.cursorcontrol;

    if ((cursorcontrol & 0x02u) != 0u) {
        x = -x;
    }
    if ((cursorcontrol & 0x04u) == 0u) {
        y = -y;
    }

    int32_t line_x = x;
    int32_t line_y = y;

    if ((cursorcontrol & 0x08u) == 0u) {
        y = 0;
        line_x = 0;
    } else {
        x = 0;
        line_y = 0;
    }

    int32_t auto_x = x;
    int32_t auto_y = y;
    if ((cursorcontrol & 0x20u) != 0u) {
        auto_x = 0;
        auto_y = 0;
    }

    jobWS.vdu5charadvance[0] = x;
    jobWS.vdu5charadvance[1] = y;
    jobWS.vdu5lineadvance[0] = line_x;
    jobWS.vdu5lineadvance[1] = line_y;
    jobWS.vdu5autoadvance[0] = auto_x;
    jobWS.vdu5autoadvance[1] = auto_y;
}
