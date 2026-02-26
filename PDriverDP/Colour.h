#ifndef PDRIVERDP_COLOUR_H
#define PDRIVERDP_COLOUR_H

#include <stdint.h>

#include "Core/Device.h"

/* Colour handling routines for the bitmap (DP) printer driver. */

uint8_t colour_rgbtogrey(uint32_t bbGGRR00);
uint8_t colour_rgbcomponentstogrey(uint32_t blue, uint32_t green, uint32_t red);

/* Map RGB to nearest printer pixel value (byte). */
uint32_t colour_rgbto256colpixval(CoreGlobalWorkspace *core_ws,
                                  uint32_t bbGGRR00);

#endif
