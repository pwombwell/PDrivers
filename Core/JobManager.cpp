#include "Core/JobManager.h"

#include <stddef.h>

#include "Core/Constants.h"
#include "Core/Device.h"
#include "Core/OS.h"

extern const uint32_t ModHandReason_Free;

static _kernel_oserror *remove_font_blocks(CoreFontBlockHeader **fontlist_ptr) {
    CoreFontBlockHeader *block = fontlist_ptr ? *fontlist_ptr : NULL;
    while (block) {
        CoreFontBlockHeader *next = block->fontblock_next;
        _kernel_oserror *err = XOS_Module(ModHandReason_Free, block, 0, NULL);
        if (err) {
            return err;
        }
        block = next;
    }
    if (fontlist_ptr) {
        *fontlist_ptr = NULL;
    }
    return NULL;
}

int findjob(CoreGlobalWorkspace *core_ws,
            uint32_t handle,
            CoreJobWorkspace **job_ws_out,
            CoreJobWorkspace ***link_ptr_out) {
    if (job_ws_out) {
        *job_ws_out = NULL;
    }
    if (link_ptr_out) {
        *link_ptr_out = NULL;
    }
    CoreJobWorkspace **link_ptr = &core_ws->printjoblist;
    CoreJobWorkspace *job_ws = core_ws->printjoblist;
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

_kernel_oserror *clearrectangles(CoreJobWorkspace *job_ws) {
    CoreUserRectangle *rect = job_ws->rectlist;
    while (rect) {
        CoreUserRectangle *next = rect->nextrectangle;
        _kernel_oserror *err = XOS_Module(ModHandReason_Free, rect, 0, NULL);
        if (err) {
            return err;
        }
        rect = next;
    }

    job_ws->rectlist = NULL;
    return NULL;
}

_kernel_oserror *deletejob(CoreGlobalWorkspace *core_ws,
                          CoreJobWorkspace *job_ws,
                          CoreJobWorkspace **link_ptr) {
    CoreJobWorkspace *saved_ws = core_ws->currentws;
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

    err = remove_font_blocks(&job_ws->jobfontlist);
    if (err) {
        return err;
    }

    if (job_ws->info_printer) {
        err = XOS_Module(ModHandReason_Free, job_ws->info_printer, 0, NULL);
        if (err) {
            return err;
        }
        job_ws->info_printer = NULL;
    }

    *link_ptr = job_ws->joblink;

    err = XOS_Module(ModHandReason_Free, job_ws, 0, NULL);
    return err;
}
