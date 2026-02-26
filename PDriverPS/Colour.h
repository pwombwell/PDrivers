#ifndef PDRIVERPS_COLOUR_H
#define PDRIVERPS_COLOUR_H

#include <stdint.h>

#include "Core/Device.h"

/* Colour handling routines for the PostScript printer driver. */

/* Convert &BBGGRR00 to grey scale using (77*R + 150*G + 28*B)/255. */
uint8_t colour_rgbtogrey(uint32_t bbGGRR00);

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
