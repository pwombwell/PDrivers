#ifndef PDRIVERDP_COLOUR_H
#define PDRIVERDP_COLOUR_H

#include <stdint.h>

#include "Core/Device.h"

class JobWS;

/* Colour handling routines for the bitmap (DP) printer driver. */

/* Map RGB to nearest printer pixel value (byte). */
uint32_t colour_rgbto256colpixval(uint32_t bbGGRR00, JobWS& job);

#endif
