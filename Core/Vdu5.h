#ifndef CORE_VDU5_H
#define CORE_VDU5_H

#include "kernel.h"

class CoreGlobalWorkspace;
class CoreJobWorkspace;

/* Initialise VDU 5 character sizes/spacings and derived advances. */
_kernel_oserror *initvdu5info(CoreGlobalWorkspace *core_ws);

/* Recalculate advances from vdu5charspace and cursorcontrol. */
void adjustvdu5advances(CoreJobWorkspace *core_job_ws);

#endif
