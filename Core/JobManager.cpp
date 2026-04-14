#include "PDriver.h"
#include "Core/JobManager.h"

#include "Constants.h"
#include "Device.h"
#include "Job.h"
#include "OS.h"
#include "UserRectangle.h"
#include "Workspace.h"

int JobManager::findjob(uint32_t handle,
            CoreJobWS **job_ws_out,
            CoreJobWS ***link_ptr_out)
{
    if (job_ws_out) {
        *job_ws_out = nullptr;
    }
    if (link_ptr_out) {
        *link_ptr_out = nullptr;
    }
    CoreJobWS **link_ptr = &m_list;
    CoreJobWS *job_ws = m_list;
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


MyError JobManager::deletejob(CoreWS& ws,
                          CoreJobWS *job_ws,
                          CoreJobWS **link_ptr)
{
    CoreJobWS* initialJob = m_current;
    m_current = job_ws;
    MyError err = font_losefont(0, ws);
    m_current = initialJob;
    if (err)
        return err;

    clearrectangles(*job_ws);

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

// `selectjob_common`
MyError JobManager::selectJob(FileHandle newHandle, const char* title, bool  illustration,
                              FileHandle& previous)
{
    MyError err;
    FileHandle previousHandle = m_current ? m_current->jobhandle : 0;

    CoreJobWS* initialJob = m_current;
    CoreJobWS** link_ptr = nullptr;

    // Check whether the old handle is zero - if not, we need to suspend
    // the old job.
    if (initialJob != nullptr) {
        err = managejob_suspend(initialJob, m_ws);
#if DevelopmentChecks
        if (err)
            return err;
#endif
    }

    // We know a change is happening. Check for the new handle being zero - if
    // so, we can simply store appropriate information and return. Otherwise,
    // search the list for the job requested and resume the job if found, or start
    // a new one if not.
    if (newHandle == 0) {
        // There is no new job. Update currenthandle and currentws, then return.
        m_current = nullptr;

        return adjustintercept(ws);
    }

    JobWS* linkPtr;
    JobWS* existing = findjob(newHandle, &linkPtr);
    if (!existing)
        // `selectjob_existingjob`
        m_current = initialJob;

        managejob_resume(initialJob, ws);

        return adjustintercept(ws);
    }

    // This is a new job. We need to allocate a new print job workspace, then
    // do the standard initialisation, then allow the printer specific code to
    // initialise it.
    CoreJobWS* newJob = managejob_allocate(newHandle, ws);
    if (!newJob) {
        err = MyError::OOM();
        goto selectjob_previousjob;
    }

    // Append to head of job list.
    m_list = new_job;

    newJob->jobfontlist.init();
    newJob->illustrationjob = illustration;

    m_current = new_job;

    err = new_job->screenVars.readForCurrentMode();
    if (!err)
        err = new_job->vdu5().init(new_job->m_cursorControl, ws);
    if (err)
        goto selectjob_deallocateandpreviousjob;

    for (i = 0; i < (sizeof(new_job->fontpalette) / sizeof(new_job->fontpalette[0])); ++i) {
        new_job->fontpalette[i] = -1;
    }

    err = XFont_CurrentFont(r0, r1, r2, r3);
    if (!err)
        err = font_fg(r1, ws);
    if (!err)
        err = font_bg(r2, ws);
    if (!err) {
        new_job->fontcoloffset = (int32_t)r3;
        err = font_coloffset((int32_t)r3, ws);
    }
    if (err)
        goto selectjob_deallocateandpreviousjob;

    {
        MyError escape_err = ws.m_escapeState.enable();
        if (!err && escape_err) {
            err = escape_err;
        }
    }
    if (!err)
        err = managejob_init((const char *)(uintptr_t)regs[1], *new_job);

    if (!err)
        err = selectjob_copyfontlist(ws, new_job);

    {
        MyError escape_err = ws.m_escapeState.disableAndCheck();
        if (!err && escape_err) {
            err = escape_err;
        }
    }
    if (err)
        goto selectjob_deallocateandpreviousjob;

    err = adjustintercept(ws);
    if (!err)
        regs[0] = old_handle;

    return err;

selectjob_deallocateandpreviousjob:
    if (new_job)
        (void)deletejob(ws, new_job, &ws.printjoblist);

selectjob_previousjob:
    m_current = old_ws;
    if (old_ws != nullptr)
        managejob_resume(old_ws, ws);

    err = adjustintercept(ws);

    if (!err)
        regs[0] = old_handle;

    return err;
}
