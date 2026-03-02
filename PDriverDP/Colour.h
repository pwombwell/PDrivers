#ifndef PDRIVERDP_COLOUR_H
#define PDRIVERDP_COLOUR_H

#include <stdint.h>

#include "Core/Device.h"

/* Colour handling routines for the bitmap (DP) printer driver. */

/* Map RGB to nearest printer pixel value (byte). */
uint32_t colour_rgbto256colpixval(CoreGlobalWorkspace *core_ws,
                                  uint32_t bbGGRR00);

#endif
