#ifndef CORE_JOBMANAGER_H
#define CORE_JOBMANAGER_H

#include <stdint.h>

#include "kernel.h"

/* Job management routines. */

class CoreGlobalWorkspace;
class CoreJobWorkspace;

/* Find a job by file handle.
 * Returns nonzero if found. link_ptr_out receives the address of the link
 * that points at the job (either CoreGlobalWorkspace::printjoblist or the
 * joblink field of the previous job).
 */
int findjob(CoreGlobalWorkspace *core_ws,
            uint32_t handle,
            CoreJobWorkspace **job_ws_out,
            CoreJobWorkspace ***link_ptr_out);

/* Unlink and delete a job workspace. */
_kernel_oserror *deletejob(CoreGlobalWorkspace *core_ws,
                          CoreJobWorkspace *job_ws,
                          CoreJobWorkspace **link_ptr);

/* Remove all rectangles from a job. */
_kernel_oserror *clearrectangles(CoreJobWorkspace *job_ws);

#endif
