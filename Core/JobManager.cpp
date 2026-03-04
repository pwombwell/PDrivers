#include "PDriver.h"
#include "Core/JobManager.h"

#include "Constants.h"
#include "Device.h"
#include "Job.h"
#include "OS.h"
#include "UserRectangle.h"
#include "Workspace.h"

int findjob(CoreGlobalWorkspace *core_ws,
            uint32_t handle,
            CoreJobWS **job_ws_out,
            CoreJobWS ***link_ptr_out) {
    if (job_ws_out) {
        *job_ws_out = NULL;
    }
    if (link_ptr_out) {
        *link_ptr_out = NULL;
    }
    CoreJobWS **link_ptr = &core_ws->printjoblist;
    CoreJobWS *job_ws = core_ws->printjoblist;
    while (job_ws) {
        if (job_ws->jobhandle == handle) {
            if (job_ws_out) {
                *job_ws_out = job_ws;
            }
            if (link_ptr_out) {
                *link_ptr_out = link_ptr;
            }
            return 1;
        }

        link_ptr = &job_ws->joblink;
        job_ws = job_ws->joblink;
    }

    return 0;
}

_kernel_oserror *clearrectangles(CoreJobWS *job_ws) {
    return job_ws->rectlist.empty();
}

_kernel_oserror *deletejob(CoreGlobalWorkspace *core_ws,
                          CoreJobWS *job_ws,
                          CoreJobWS **link_ptr) {
    CoreJobWS *saved_ws = core_ws->currentws;
    core_ws->currentws = job_ws;
    _kernel_oserror *err = font_losefont(0, core_ws);
    core_ws->currentws = saved_ws;
    if (err) {
        return err;
    }

    err = clearrectangles(job_ws);
    if (err) {
        return err;
    }

    err = job_ws->jobfontlist.empty();
    if (err) {
        return err;
    }

    if (job_ws->info.printer) {
        if ((err = rma_free(job_ws->info.printer)) != nullptr)
            return err;

        job_ws->info.printer = nullptr;
    }

    *link_ptr = job_ws->joblink;

    return rma_free(job_ws);
}
