#ifndef PDRIVERPS_COLOUR_H
#define PDRIVERPS_COLOUR_H

#include <stdint.h>

#include "Core/Device.h"

/* Colour handling routines for the PostScript printer driver. */

/* Ensure the correct colour is set in the PostScript output. */
_kernel_oserror *colour_ensure(CoreWS& ws);

#endif
