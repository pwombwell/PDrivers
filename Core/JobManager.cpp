#include "PDriver.h"
#include "Core/JobManager.h"

#include "Constants.h"
#include "Device.h"
#include "Job.h"
#include "OS.h"
#include "UserRectangle.h"
#include "Workspace.h"

int findjob(CoreWS& ws,
            uint32_t handle,
            CoreJobWS **job_ws_out,
            CoreJobWS ***link_ptr_out) {
    if (job_ws_out) {
        *job_ws_out = nullptr;
    }
    if (link_ptr_out) {
        *link_ptr_out = nullptr;
    }
    CoreJobWS **link_ptr = &ws.printjoblist;
    CoreJobWS *job_ws = ws.printjoblist;
    while (job_ws)
{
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

void clearrectangles(CoreJobWS *job_ws)
{
    job_ws->rectlist.empty();
}

MyError deletejob(CoreWS& ws,
                          CoreJobWS *job_ws,
                          CoreJobWS **link_ptr)
{
    CoreJobWS *saved_ws = ws.currentws;
    ws.currentws = job_ws;
    MyError err = font_losefont(0, ws);
    ws.currentws = saved_ws;
    if (err) {
        return err;
    }

    clearrectangles(job_ws);

    job_ws->jobfontlist.empty();

    if (job_ws->info.printer) {
        if ((err = rma_free(job_ws->info.printer)) != nullptr)
            return err;

        job_ws->info.printer = nullptr;
    }

    *link_ptr = job_ws->joblink;

    managejob_destroy(job_ws);

    return nullptr;
}
