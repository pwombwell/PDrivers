#ifndef CORE_COLOUR_H
#define CORE_COLOUR_H

#include <stdint.h>

class CoreJobWS;

/* Colour handling routines. */
extern uint32_t intcolour_readpalette(uint32_t pixval, uint32_t entries);

/* Lookup the RGB value for a GCOL+tint combination. */
uint32_t gcol_lookup(uint32_t gcol_tint, const CoreJobWS& jobWS);

/* Lookup the RGB value for a pixel value in bits 0-7. */
uint32_t pixval_lookup(uint32_t pixval, const CoreJobWS& jobWS);

/* Read the current VDU variables into the job workspace. */
MyError readcurvduvariables(CoreJobWS& jobWS);

/* Determine the foreground or background colour.
 * Returns nonzero if colour lookup succeeded and rgb_out is valid.
 */
int gcol_lookupfgorbg(int want_background,
                      uint32_t disabled_mask,
                      uint32_t *rgb_out,
                    CoreJobWS& jobWS);
int gcol_lookupfg(uint32_t disabled_mask,
                  uint32_t *rgb_out,
                CoreJobWS& jobWS);
int gcol_lookupbg(uint32_t disabled_mask,
                  uint32_t *rgb_out,
                CoreJobWS& jobWS);

#endif
