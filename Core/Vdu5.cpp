#include "PDriver.h"
#include "Vdu5.h"

#include "Device.h"
#include "Job.h"
#include "Workspace.h"

_kernel_oserror *initvdu5info(CoreGlobalWorkspace *core_ws) {
    _kernel_oserror *err = vdu5_flush(core_ws);
    if (err) {
        return err;
    }

    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    core_job_ws->vdu5charsize[0] = 16;
    core_job_ws->vdu5charsize[1] = 32;
    core_job_ws->vdu5charspace[0] = 16;
    core_job_ws->vdu5charspace[1] = 32;
    core_job_ws->cursorcontrol = 0x40u;

    adjustvdu5advances(core_job_ws);
    return NULL;
}

void adjustvdu5advances(CoreJobWorkspace *core_job_ws) {
    int32_t x = core_job_ws->vdu5charspace[0];
    int32_t y = core_job_ws->vdu5charspace[1];
    uint8_t cursorcontrol = core_job_ws->cursorcontrol;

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

    core_job_ws->vdu5charadvance[0] = x;
    core_job_ws->vdu5charadvance[1] = y;
    core_job_ws->vdu5lineadvance[0] = line_x;
    core_job_ws->vdu5lineadvance[1] = line_y;
    core_job_ws->vdu5autoadvance[0] = auto_x;
    core_job_ws->vdu5autoadvance[1] = auto_y;
}
