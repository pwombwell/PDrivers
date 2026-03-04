#ifndef CORE_JOBMANAGER_H
#define CORE_JOBMANAGER_H

#include <stdint.h>

/* Job management routines. */

class CoreGlobalWorkspace;
class CoreJobWS;

/* Find a job by file handle.
 * Returns nonzero if found. link_ptr_out receives the address of the link
 * that points at the job (either CoreGlobalWorkspace::printjoblist or the
 * joblink field of the previous job).
 */
int findjob(CoreGlobalWorkspace *core_ws,
            uint32_t handle,
            CoreJobWS **job_ws_out,
            CoreJobWS ***link_ptr_out);

/* Unlink and delete a job workspace. */
_kernel_oserror *deletejob(CoreGlobalWorkspace *core_ws,
                          CoreJobWS *job_ws,
                          CoreJobWS **link_ptr);

/* Remove all rectangles from a job. */
_kernel_oserror *clearrectangles(CoreJobWS *job_ws);

#endif
