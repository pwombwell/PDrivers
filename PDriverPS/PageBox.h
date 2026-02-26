#ifndef PDRIVERPS_PAGEBOX_H
#define PDRIVERPS_PAGEBOX_H

#include "Core/Device.h"

/* Page control entry points are declared in Core/Device.h. */

extern const char prologue_filename[];
extern const char prologue2_filename[];
extern const char epilogue_filename[];
extern const char psfeed_filename[];
extern const char pspaper_filename[];

_kernel_oserror *pagebox_insertfile(const char *filename,
                                   CoreGlobalWorkspace *core_ws);

#endif
