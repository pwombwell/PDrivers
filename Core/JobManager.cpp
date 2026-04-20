#include "kernel.h"
#include <stdio.h>

#include "PDriver.h"
#include "JobManager.h"

#include "Device.h"
#include "FontBlock.h"
#include "Intercept.h"
#include "Job.h"
#include "OS.h"
#include "Workspace.h"

#include "RLibX/Utils/String.h"

#include <string.h>

// `selectjob_copyfontlist`
// Copy the current global font list and allocate it to the current job,
// this is required so that the global list can be removed and not disturb
// the local one to this job.  Copying the blocks results in them being linked
// in the wrong order.
static MyError copyFontList(CoreWS& ws, CoreJobWS& job)
{
    for (const FontBlock* block = ws.fontlist.head();
         block != nullptr;
         block = block->next())
    {
        FontBlock* clone = block->clone();
        if (clone == nullptr)
            return MyError::OOM();

        job.jobfontlist.addTail(clone);
    }

    return nullptr;
}

JobManager::JobManager(CoreWS& ws)
    : m_ws(ws)
    , m_current(nullptr)
    , m_list(nullptr)
{
}

CoreJobWS* JobManager::findJob(FileHandle handle,
                               CoreJobWS*** linkPtrOut)
{
    if (linkPtrOut != nullptr)
        *linkPtrOut = nullptr;

    CoreJobWS** linkPtr = &m_list;
    CoreJobWS* jobWS = m_list;
    while (jobWS != nullptr) {
        if (jobWS->jobhandle == handle) {
            if (linkPtrOut != nullptr)
                *linkPtrOut = linkPtr;

            return jobWS;
        }

        linkPtr = &jobWS->joblink;
        jobWS = jobWS->joblink;
    }

    return nullptr;
}

MyError JobManager::deleteJob(CoreJobWS* jobWS)
{
    CoreJobWS** linkPtr = nullptr;
    if (jobWS != nullptr)
        (void)findJob(jobWS->jobhandle, &linkPtr);

    return deleteJob(jobWS, linkPtr);
}

MyError JobManager::deleteJob(CoreJobWS* jobWS,
                              CoreJobWS** linkPtr)
{
    if (jobWS == nullptr)
        return nullptr;

    if (linkPtr == nullptr)
        return nullptr;

    CoreJobWS* initialJob = m_current;
    m_current = jobWS;
    MyError err = font_losefont(0, m_ws);
    m_current = initialJob;
    if (err != nullptr)
        return err;

    jobWS->clearRectangles();
    jobWS->jobfontlist.empty();

    *linkPtr = jobWS->joblink;

    managejob_destroy(jobWS);

    return nullptr;
}

MyError JobManager::selectJob(FileHandle newHandle,
                              const char* title,
                              bool illustration,
                              FileHandle& previous)
{
    MyError err;
    CoreJobWS* oldJob = m_current;
    CoreJobWS* newJob = nullptr;

    static _kernel_oserror e;
    const char* newname;



    previous = oldJob != nullptr ? oldJob->jobhandle : 0;

    if (oldJob != nullptr) {
        err = managejob_suspend(oldJob, m_ws);
#ifdef DevelopmentChecks
#if DevelopmentChecks
        if (err != nullptr) {
            (void)adjustintercept(m_ws);
            return err;
        }
#endif
#endif
    }

    if (newHandle == 0) {
        m_current = nullptr;
        return adjustintercept(m_ws);
    }


    CoreJobWS** linkPtr = nullptr;
    CoreJobWS* existingJob = findJob(newHandle, &linkPtr);
    if (existingJob != nullptr) {
        m_current = existingJob;
        (void)managejob_resume(existingJob, m_ws);
        return adjustintercept(m_ws);
    }

    newJob = managejob_allocate(newHandle, illustration, m_ws);
    if (newJob == nullptr) {
        err = MyError::OOM();
        goto selectJobPreviousJob;
    }
    
    newJob->joblink = m_list;
    m_list = newJob;
    m_current = newJob;

newname = newJob->info.printerName();
sprintf(e.errmess, "job:%p name:%p m_current:%p", newJob, newname, m_current);
return &e;

    sprintf(e.errmess, "after setting name to:'%s' '%s'", newname ? newname : "<null>",
        newJob->info.printerName());
return &e;

//return &e;
    (void)newJob->info.setName(m_ws.globalInfo.printerName());

            e.errnum = 56;
newname = m_ws.globalInfo.printerName();
sprintf(e.errmess, "after setting name to:'%s' '%s'", newname ? newname : "<null>",
        newJob->info.printerName());
return &e;

    err = newJob->screenVars.readForCurrentMode();
    if (err == nullptr)
        err = newJob->vdu5().init(newJob->m_cursorControl, m_ws);
    if (err != nullptr)
        goto selectJobDeallocateAndPreviousJob;

    {
        FontHandle font;
        uint32_t currentFg = 0;
        uint32_t currentBg = 0;
        uint32_t offset = 0;

        err = XFont_CurrentFont(font, currentFg, currentBg, offset);
        if (err == nullptr)
            err = font_fg(currentFg, m_ws);
        if (err == nullptr)
            err = font_bg(currentBg, m_ws);
        if (err == nullptr) {
            newJob->fontcoloffset = (int32_t)offset;
            err = font_coloffset((int32_t)offset, m_ws);
        }
    }
    if (err != nullptr)
        goto selectJobDeallocateAndPreviousJob;

    {
        MyError escapeErr = m_ws.m_escapeState.enable();
        if (err == nullptr && escapeErr != nullptr)
            err = escapeErr;
    }
    if (err == nullptr)
        err = managejob_init(title, *newJob, m_ws);
    if (err == nullptr)
        err = copyFontList(m_ws, *newJob);
    {
        MyError escapeErr = m_ws.m_escapeState.disableAndCheck();
        if (err == nullptr && escapeErr != nullptr)
            err = escapeErr;
    }
    if (err != nullptr)
        goto selectJobDeallocateAndPreviousJob;

    return adjustintercept(m_ws);

selectJobDeallocateAndPreviousJob:
    if (newJob != nullptr)
        (void)deleteJob(newJob, &m_list);

selectJobPreviousJob:
    m_current = oldJob;
    if (oldJob != nullptr)
        (void)managejob_resume(oldJob, m_ws);

    {
        MyError adjustErr = adjustintercept(m_ws);
        if (err == nullptr && adjustErr != nullptr)
            err = adjustErr;
    }

    return err;
}

MyError JobManager::endJob(FileHandle fileHandle)
{
    MyError err, escapeErr;

    CoreJobWS* job;
    CoreJobWS** link_ptr;

    job = findJob(fileHandle, &link_ptr);
    if (job == nullptr) {
        (void)adjustintercept(m_ws);

        return m_ws.messages.lookupError(ErrorBlock_PrintNoSuchJob);
    }

    CoreJobWS* savedJob = m_current;
    err = job->checkPersistentError();
    if (err)
        return err;

    if (job->illustrationjob && job->numberofpages != 1)
        err = m_ws.messages.lookupError(ErrorBlock_PrintNotOnePage);

    if (!err && job->copiestodo != 0)
        err = m_ws.messages.lookupError(ErrorBlock_PrintPrintingPage);

    escapeErr = m_ws.m_escapeState.enable();
    if (!err && escapeErr)
        err = escapeErr;

    if (!err)
        err = managejob_finalise(job, m_ws);

    escapeErr = m_ws.m_escapeState.disableAndCheck();
    if (!err && escapeErr)
        err = escapeErr;

    if (!err)
        err = deleteJob(job, link_ptr);

    if (err)
        return job->makePersistentError(err, m_ws);

    if (m_current == job) {
        m_current = nullptr;
        return adjustintercept(m_ws);
    }

    return nullptr;
}

MyError JobManager::abortJob(FileHandle fileHandle)
{
    MyError err;

    CoreJobWS* job;
    CoreJobWS** link_ptr;

    job = findJob(fileHandle, &link_ptr);
    if (job == nullptr)
        return m_ws.messages.lookupError(ErrorBlock_PrintNoSuchJob);

    // Call PDriver via Device.h.
    MyError abortErr = managejob_abort(job, m_ws);

    MyError deleteErr = deleteJob(job, link_ptr);

    err = abortErr ? abortErr : deleteErr;

    if (!err) {
        m_ws.m_countingPass = false;
        if (m_current == job)
            m_current = nullptr;
    }

    MyError adjustErr = adjustintercept(m_ws);
    if (!err && adjustErr)
        return adjustErr;

    return err;
}

MyError JobManager::reset()
{
    MyError err = nullptr;

    while (m_list != nullptr && !err) {
        CoreJobWS* job = m_list;

        MyError abortErr = managejob_abort(job, m_ws);
        MyError deleteErr = deleteJob(job);

        err = abortErr ? abortErr : deleteErr;
    }

    m_current = nullptr;

    MyError adjustErr = adjustintercept(m_ws);
    if (!err && adjustErr)
        err = adjustErr;

    if (!err)
        m_ws.fontlist.empty();

    return err;
}
