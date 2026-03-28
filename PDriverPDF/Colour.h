#ifndef PDRIVERPDF_COLOUR_H
#define PDRIVERPDF_COLOUR_H

#include "Core/Device.h"

/* Colour handling routines for the PostScript printer driver. */

/* Ensure the correct colour is set in the PDF output. */
MyError colour_ensure(CoreWS& ws);

#ifdef __cplusplus
MyError colour_setrealrgb(int32_t handle,
                                  CoreWS& ws,
                                  uint32_t bbGGRR00);
MyError colour_ensure(int32_t handle,
                              CoreWS& ws);
#endif

#endif
