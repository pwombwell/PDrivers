#ifndef CORE_VDU5_H
#define CORE_VDU5_H

class CoreWS;
class CoreJobWS;

/* Initialise VDU 5 character sizes/spacings and derived advances. */
_kernel_oserror *initvdu5info(CoreWS& ws);

/* Recalculate advances from the current VDU 5 spacing and cursor control. */
void adjustvdu5advances(CoreJobWS* coreJobWS);

#endif
