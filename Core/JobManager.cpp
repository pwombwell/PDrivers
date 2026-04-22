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

MyError JobManager::deleteJob(CoreJobWS* job,
                              CoreJobWS** linkPtr)
{
    if (job == nullptr)
        return nullptr;

    if (linkPtr == nullptr)
        return nullptr;

    debugLog("JobManager::deleteJob %u", job->jobhandle);

    // Lose slaved fonts
    MyError err = font_losefont(0, *job);
    if (err != nullptr)
        return err;

    // Remove rectangles list
    job->clearRectangles();
    // And, finally, remove the fonts attached to the job
    job->jobfontlist.empty();

    *linkPtr = job->joblink;
    if (m_current == job) {
        debugLog("m_current was job. filehandle:%u", job->jobhandle);
        m_current = nullptr;
    }

    managejob_destroy(job);

    return nullptr;
}

MyError JobManager::selectJob(FileHandle newHandle,
                              const char* title,
                              bool illustration,
                              FileHandle& previous)
{
    MyError err;

    CoreJobWS* prevJob = m_current;
    previous = prevJob ? prevJob->jobhandle : 0;

    if (m_current && m_current->jobhandle == newHandle)
        return nullptr;

    CoreJobWS* newJob;

    static _kernel_oserror e;
    const char* newname;


    if (prevJob != nullptr) {
        err = managejob_suspend(prevJob, m_ws);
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


    (void)newJob->info.setName(m_ws.globalInfo.printerName());
    
    debugLog("select A");

    char sp;
    debugLog("selectjob newJob:%p vdu5:%p cursor:%u textpos:%u sp:%p",
                newJob, &newJob->vdu5(), newJob->m_cursorControl, 
                newJob->wrch().textBufferPos(), &sp);

//m_current = 0;
//m_list = 0;
//return &e;
    debugLog("select A1");
    debugLog("select A2");
    debugLog("select A3");
    debugLog("select A4");
    debugLog("select A5");
    debugLog("select A6");
    debugLog("select A7");
    debugLog("select A8");
    debugLog("select A9");
    debugLog("select A10");
    debugLog("select A11");

    newJob->joblink = m_list;
    m_list = newJob;
    m_current = newJob;

    debugLog("select B");
//    sprintf(e.errmess, "after setting name to:'%s' '%s'", newname ? newname : "<null>",
//        newJob->info.printerName());
//return &e;

//return &e;

//            e.errnum = 56;
//newname = m_ws.globalInfo.printerName();
//sprintf(e.errmess, "after setting name to:'%s' '%s'", newname ? newname : "<null>",
//        newJob->info.printerName());
//return &e;

    err = newJob->screenVars.readForCurrentMode();
#if 1
{
    debugLog("select C1");
    debugLog("select C1a");
VDU5* vdu = &newJob->vdu5();
debugLog("select C2 vdu:%p", vdu);
uint8_t* cursor = &newJob->m_cursorControl;
debugLog("select C3 cursor:%p", cursor);
CoreWS* wsp = &m_ws;
debugLog("select C4 ws:%p", wsp);
if (err == nullptr)
    err = vdu->init(*newJob);
debugLog("select D");
}
#else
    debugLog("select C");
    if (err == nullptr)
        err = newJob->vdu5().init(*newJob);
    debugLog("select D");
#endif
    if (err != nullptr)
        goto selectJobDeallocateAndPreviousJob;

    debugLog("select E");
    {
        FontHandle font;
        uint32_t currentFg = 0;
        uint32_t currentBg = 0;
        uint32_t offset = 0;

        err = XFont_CurrentFont(font, currentFg, currentBg, offset);
        if (err == nullptr)
            err = font_fg(currentFg, *newJob);
        if (err == nullptr)
            err = font_bg(currentBg, *newJob);
        if (err == nullptr) {
            newJob->fontcoloffset = (int32_t)offset;
            err = font_coloffset((int32_t)offset, *newJob);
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
    debugLog("selectJobDeallocateAndPreviousJob");
    if (newJob != nullptr)
        (void)deleteJob(newJob, &m_list);

selectJobPreviousJob:
    debugLog("selectJobPreviousJob");
    m_current = prevJob;
    if (prevJob != nullptr)
        (void)managejob_resume(prevJob, m_ws);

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

    CoreJobWS* jobPtr;
    CoreJobWS** link_ptr;

    jobPtr = findJob(fileHandle, &link_ptr);
    if (jobPtr == nullptr) {
        (void)adjustintercept(m_ws);

        return m_ws.messages.lookupError(ErrorBlock_PrintNoSuchJob);
    }

    CoreJobWS& job(*jobPtr);

    bool wasCurrentJob = m_current == &job;
    if (job.hasPersistentError())
        return job.getPersistentError();

    if (job.illustrationjob && job.numberofpages != 1)
        return job.makePersistentError(OS::ErrorView(ErrorBlock_PrintNotOnePage));

    if (job.copiestodo != 0)
        return job.makePersistentError(OS::ErrorView(ErrorBlock_PrintPrintingPage));

    ScopedEscapeEnable esc(m_ws.m_escapeState);
    if ((err = esc.enable()) != nullptr)
        return job.makePersistentError(err);

    // 'esc' will go out of scope, but not report its error, matching asm.
    if ((err = managejob_finalise(&job, m_ws)) != nullptr)
        return job.makePersistentError(err);

    if ((err = esc.disableAndCheck()) != nullptr)
        return job.makePersistentError(err);

    if ((err = deleteJob(&job, link_ptr)) != nullptr)
        return job.makePersistentError(err);
    // Oh, for lambdas... So many makePersistentErrors.
    
    if (wasCurrentJob)
        return adjustintercept(m_ws);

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

    debugLog("deleted job.. m_current:%p", m_current);

    err = abortErr ? abortErr : deleteErr;

    if (!err)
        m_ws.m_countingPass = false;

    MyError adjustErr = adjustintercept(m_ws);
    debugLog("abortJob returning with err:%p adjustErr:%p", err.message(), adjustErr.message());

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
