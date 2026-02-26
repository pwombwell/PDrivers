#ifndef CORE_COLOUR_H
#define CORE_COLOUR_H

#include <stdint.h>

#include "kernel.h"
#include "Core/Workspace.h"

/* Colour handling routines. */

/* Lookup the RGB value for a GCOL+tint combination. */
uint32_t gcol_lookup(const CoreJobWorkspace *core_job_ws, uint32_t gcol_tint);

/* Lookup the RGB value for a pixel value in bits 0-7. */
uint32_t pixval_lookup(const CoreJobWorkspace *core_job_ws, uint32_t pixval);

/* Read the current VDU variables into the job workspace. */
_kernel_oserror *readcurvduvariables(CoreJobWorkspace *core_job_ws);

/* Determine the foreground or background colour.
 * Returns nonzero if colour lookup succeeded and rgb_out is valid.
 */
int gcol_lookupfgorbg(CoreJobWorkspace *core_job_ws,
                      int want_background,
                      uint32_t disabled_mask,
                      uint32_t *rgb_out);
int gcol_lookupfg(CoreJobWorkspace *core_job_ws,
                  uint32_t disabled_mask,
                  uint32_t *rgb_out);
int gcol_lookupbg(CoreJobWorkspace *core_job_ws,
                  uint32_t disabled_mask,
                  uint32_t *rgb_out);

#endif
