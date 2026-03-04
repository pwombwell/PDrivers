#ifndef CORE_VDU5_H
#define CORE_VDU5_H

class CoreWS;
class CoreJobWS;

/* Initialise VDU 5 character sizes/spacings and derived advances. */
_kernel_oserror *initvdu5info(CoreWS *core_ws);

/* Recalculate advances from vdu5charspace and cursorcontrol. */
void adjustvdu5advances(CoreJobWS *core_job_ws);

#endif
