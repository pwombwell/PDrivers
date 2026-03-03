#ifndef PDRIVERDP_PRIVATE_H
#define PDRIVERDP_PRIVATE_H

#include <stdint.h>

#include "kernel.h"

#include "PDriverDP/Constants.h"
#include "PDriverDP/GlobalWS.h"
#include "PDriverDP/JobWS.h"

class CoreGlobalWorkspace;
class CoreJobWorkspace;

/* Private helper routines for the bitmap (DP) printer driver. */

/* PDumper call context (mirrors register usage in assembler). */
typedef struct PDumperCall {
    uint32_t r0;
    uint32_t r1;
    uint32_t r2;
    uint32_t r3;
    uint32_t r4;
    uint32_t r5;
    uint32_t r6;
    uint32_t r7;
    uint32_t r8;
} PDumperCall;

typedef _kernel_oserror *(*PDumperEntry)(void *workspace,
                                        uint32_t reason,
                                        PDumperCall *call);

/* Common VDU output helpers (passthrough aware). */
_kernel_oserror *vdu_char(CoreGlobalWorkspace *core_ws, uint8_t ch);
_kernel_oserror *vdu_stringN(CoreGlobalWorkspace *core_ws,
                            const uint8_t *data,
                            uint32_t len);
_kernel_oserror *vdu_pair(CoreGlobalWorkspace *core_ws, uint32_t value);
_kernel_oserror *vdu_counted_string(CoreGlobalWorkspace *core_ws,
                                   const uint8_t *data);

/* Coordinate scaling helpers. */
int32_t XScale(PDriverDPJobWorkspace *job_ws, int32_t value);
int32_t YScale(PDriverDPJobWorkspace *job_ws, int32_t value);
int32_t Divide(int32_t value, int32_t divisor);

/* PDumper call helpers. */
_kernel_oserror *CallPDumper(CoreGlobalWorkspace *core_ws,
                            uint32_t reason,
                            PDumperCall *call);
_kernel_oserror *CallPDumperForJob(PDriverDPJobWorkspace *job_ws,
                                  CoreGlobalWorkspace *core_ws,
                                  uint32_t reason,
                                  PDumperCall *call);

/* Sprite redirection helpers. */
_kernel_oserror *redirect_output(PDriverDPJobWorkspace *job_ws,
                                CoreGlobalWorkspace *core_ws);
_kernel_oserror *restore_output_state(PDriverDPJobWorkspace *job_ws,
                                     CoreGlobalWorkspace *core_ws);
_kernel_oserror *pass_spriteop(CoreGlobalWorkspace *core_ws,
                              uint32_t *r0,
                              uint32_t *r1,
                              uint32_t *r2,
                              uint32_t *r3,
                              uint32_t *r4,
                              uint32_t *r5,
                              uint32_t *r6,
                              uint32_t *r7);
_kernel_oserror *myspriteop(PDriverDPJobWorkspace *job_ws,
                           CoreGlobalWorkspace *core_ws,
                           uint32_t *r0,
                           uint32_t *r1,
                           uint32_t *r2,
                           uint32_t *r3,
                           uint32_t *r4,
                           uint32_t *r5,
                           uint32_t *r6,
                           uint32_t *r7);

/* Geometry helpers used by sprite transformation. */
void transform_point(const int32_t *matrix, int32_t x, int32_t y,
                     int32_t *out_x, int32_t *out_y);
void update_limits(int32_t *limits, int32_t x, int32_t y);

/* 64-bit arithmetic helpers. */
void full_signed_multiply(int32_t a, int32_t b, int32_t *lo, int32_t *hi);
void full_multiply(uint32_t a, uint32_t b, uint32_t *lo, uint32_t *hi);
void extended_divide(int32_t dividend_hi, int32_t dividend_lo,
                     uint32_t divisor, int32_t *quotient,
                     uint32_t *remainder);

/* Misc helpers. */
void divide_and_scale(int32_t value, int32_t divisor, int32_t *out);
uint32_t SquareRoot(uint32_t value);
uint32_t BigSquareRoot(uint32_t hi, uint32_t lo);

/* Rotation helpers (still provided in assembler if not converted). */
_kernel_oserror *copysprite_withrotate(PDriverDPJobWorkspace *job_ws,
                                      CoreGlobalWorkspace *core_ws,
                                      uint32_t sprite_ptr,
                                      int32_t rotation);

/* External constants (from system headers / assembler). */
extern const uint32_t PDumperReason_StartJob;
extern const uint32_t PDumperReason_StartPage;
extern const uint32_t PDumperReason_EndPage;
extern const uint32_t PDumperReason_OutputDump;
extern const uint32_t PDumperReason_ColourSet;
extern const uint32_t PDumperReason_SetDriver;
extern const uint32_t PDumperReason_MiscOp;
extern const uint32_t PDumperReason_AbortJob;

extern const uint32_t UpCall_PDumperAction;

#ifndef SpriteReason_SelectSprite
extern const uint32_t SpriteReason_SelectSprite;
#endif
#ifndef SpriteReason_SwitchOutputToSprite
extern const uint32_t SpriteReason_SwitchOutputToSprite;
#endif
#ifndef SpriteReason_RemoveLeftHandWastage
extern const uint32_t SpriteReason_RemoveLeftHandWastage;
#endif

#ifndef passthrough_wrch
extern const uint32_t passthrough_wrch;
#endif
#ifndef passthrough_spr
extern const uint32_t passthrough_spr;
#endif

#endif
