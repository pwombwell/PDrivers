#ifndef CORE_JOBMANAGER_H
#define CORE_JOBMANAGER_H

// #include "RLibX/Utils/DList.h"

#include "RLib/RLib.h"

class CoreWS;
class CoreJobWS;

class JobManager
{
public:
    JobManager() : m_current(nullptr), m_list(nullptr) {}

    CoreJobWS* current() const { return m_current; }

    // For iteration - maybe replace with a Visitor interface to emulate lambdas?
    // If so, (based on current callers) that callback mechanism should
    // temporarily set current job per iteration.
    // MyError forEachJobPreservingCurrent(JobVisitor& visitor);...
    CoreJobWS* list() const { return m_list; }
    void temporarilySetJob(CoreJobWS* job) { m_current = job; }

    // Find a job by file handle.
    // Returns nonzero if found. link_ptr_out receives the address of the link
    // that points at the job (either CoreWS::printjoblist or the
    // joblink field of the previous job).
    CoreJobWS* findjob(uint32_t handle,
                CoreJobWS **link_ptr_out);
    
    MyError selectJob(FileHandle file, const char* title, bool illustration,
                      FileHandle& previousJob);

    /* Unlink and delete a job workspace. */
    MyError deletejob(CoreJobWS *job_ws, CoreJobWS **link_ptr);

    /* Remove all rectangles from a job. */
    void clearrectangles(CoreJobWS& job_ws);

private:
    CoreJobWS* m_current;

    // FIXME: To become List or DList, depending on my mood. findjob is horrid, so DList.
    CoreJobWS* m_list;
};

#endif
