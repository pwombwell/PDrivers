#ifndef PDRIVERPS_COLOUR_H
#define PDRIVERPS_COLOUR_H

#include <stdint.h>

#include "Core/Device.h"

/* Colour handling routines for the PostScript printer driver. */

/* Ensure the correct colour is set in the PostScript output. */
_kernel_oserror *colour_ensure(CoreGlobalWorkspace *core_ws);

#ifdef __cplusplus
_kernel_oserror *colour_setrealrgb(int32_t handle,
                                  CoreGlobalWorkspace *core_ws,
                                  uint32_t bbGGRR00);
_kernel_oserror *colour_ensure(int32_t handle,
                              CoreGlobalWorkspace *core_ws);
#endif

#endif
