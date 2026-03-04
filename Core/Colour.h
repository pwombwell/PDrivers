#ifndef CORE_COLOUR_H
#define CORE_COLOUR_H

#include <stdint.h>

class CoreJobWS;

/* Colour handling routines. */

/* Lookup the RGB value for a GCOL+tint combination. */
uint32_t gcol_lookup(uint32_t gcol_tint, const CoreJobWS *core_job_ws);

/* Lookup the RGB value for a pixel value in bits 0-7. */
uint32_t pixval_lookup(uint32_t pixval, const CoreJobWS *core_job_ws);

/* Read the current VDU variables into the job workspace. */
_kernel_oserror *readcurvduvariables(CoreJobWS *core_job_ws);

/* Determine the foreground or background colour.
 * Returns nonzero if colour lookup succeeded and rgb_out is valid.
 */
int gcol_lookupfgorbg(int want_background,
                      uint32_t disabled_mask,
                      uint32_t *rgb_out,
                    CoreJobWS *core_job_ws);
int gcol_lookupfg(uint32_t disabled_mask,
                  uint32_t *rgb_out,
                CoreJobWS *core_job_ws);
int gcol_lookupbg(uint32_t disabled_mask,
                  uint32_t *rgb_out,
                CoreJobWS *core_job_ws);

#endif
