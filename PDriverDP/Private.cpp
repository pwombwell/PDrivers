#include "Core/PDriver.h"
#include "Private.h"

#include "PDriverDP.h"

#include "Core/Constants.h"
#include "Core/Error.h"
#include "Core/Intercept.h"
#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/Workspace.h"

#include "RLib/Sprite.h"

#include <string.h>

/* ---- VDU helpers ---- */

_kernel_oserror *vdu_char(CoreWS *core_ws, uint8_t ch) {
    uint8_t saved = core_ws->passthrough;
    core_ws->passthrough = (uint8_t)(saved | passthrough_wrch);
    _kernel_oserror *err = XOS_WriteC((uint32_t)ch);
    core_ws->passthrough = saved;
    return err;
}

_kernel_oserror *vdu_stringN(CoreWS *core_ws,
                            const uint8_t *data,
                            uint32_t len) {
    uint8_t saved = core_ws->passthrough;
    core_ws->passthrough = (uint8_t)(saved | passthrough_wrch);
    _kernel_oserror *err = XOS_WriteN(data, len);
    core_ws->passthrough = saved;
    return err;
}

_kernel_oserror *vdu_pair(CoreWS *core_ws, uint32_t value) {
    _kernel_oserror *err = vdu_char(core_ws, (uint8_t)(value & 0xFFu));
    if (err) {
        return err;
    }
    return vdu_char(core_ws, (uint8_t)((value >> 8) & 0xFFu));
}

_kernel_oserror *vdu_counted_string(CoreWS *core_ws,
                                   const uint8_t *data) {
    if (!data) {
        return NULL;
    }
    uint32_t len = data[0];
    return vdu_stringN(core_ws, data + 1, len);
}

/* ---- Coordinate scaling ---- */

int32_t Divide(int32_t value, int32_t divisor) {
    if (divisor == 0) {
        return 0;
    }
    int32_t sign = (value < 0) ? -1 : 1;
    int64_t abs_val = (value < 0) ? -(int64_t)value : (int64_t)value;
    abs_val += (divisor >> 1);
    int64_t q = abs_val / divisor;
    return (int32_t)(sign * q);
}

static int32_t scale_value(int32_t value, int32_t scale) {
    int64_t product = (int64_t)value * (int64_t)scale;
    int64_t scaled = (product >> 16);
    scaled <<= bufferpix_l2size;
    return (int32_t)scaled;
}

int32_t XScale(JobWS *job_ws, int32_t value) {
    int32_t scaled = scale_value(value, (int32_t)job_ws->job_currentXscale);
    return Divide(scaled, 180);
}

int32_t YScale(JobWS *job_ws, int32_t value) {
    int32_t scaled = scale_value(value, (int32_t)job_ws->job_currentYscale);
    return Divide(scaled, 180);
}

/* ---- PDumper helpers ---- */

static _kernel_oserror *call_pdumper_entry(PDumperRecord *pdumper,
                                          uint32_t reason,
                                          PDumperCall *call) {
    if (!pdumper || !pdumper->branch_table) {
        return NULL;
    }
    PDumperEntry entry = (PDumperEntry)pdumper->branch_table;
    return entry(pdumper->workspace, reason, call);
}

_kernel_oserror *CallPDumper(CoreWS *core_ws,
                            uint32_t reason,
                            PDumperCall *call) {
    if (!core_ws) {
        return NULL;
    }
    PDriverWS *dp_ws = (PDriverWS *)core_ws;
    _kernel_oserror *err = enableescapes(core_ws);
    if (err) {
        return err;
    }

    PDumperRecord *pdumper = (PDumperRecord *)(uintptr_t)dp_ws->printer_pdumper_pointer;

#if Libra1
    if (call) {
        uint32_t strip_type = 0;
        if (reason == PDumperReason_SetDriver) {
            const uint8_t *cfg = (const uint8_t *)(uintptr_t)call->r4;
            strip_type = cfg ? (uint32_t)cfg[4] : 0u;
        } else {
            strip_type = call->r2 & 0xFFu;
        }
        uint32_t mask = 1u << strip_type;
        if ((pdumper->striptypemask & mask) == 0u) {
            extern const _kernel_oserror ErrorBlock_PDumperBadStrip;
            return XPDumper_LookupError(&ErrorBlock_PDumperBadStrip, "PDriverDP");
        }
    }
#endif

#if MakeUpCallsAtEntry
    {
        uint32_t r0 = UpCall_PDumperAction;
        uint32_t r1 = 0;
        XOS_UpCall(r0, r1, NULL);
    }
#endif

    err = call_pdumper_entry(pdumper, reason, call);

#if MakeUpCallsAtExit
    {
        uint32_t r0 = UpCall_PDumperAction;
        uint32_t r1 = 1u;
        if (err) {
            r1 |= 2u;
        }
        XOS_UpCall(r0, r1, NULL);
        if (r1 & 2u) {
            /* Preserve error if signalled. */
        }
    }
#endif

    _kernel_oserror *err2 = disableandcheckescapes(core_ws);
    return err ? err : err2;
}

_kernel_oserror *CallPDumperForJob(JobWS *job_ws,
                                  CoreWS *core_ws,
                                  uint32_t reason,
                                  PDumperCall *call) {
    if (!job_ws || !core_ws) {
        return NULL;
    }
    _kernel_oserror *err = enableescapes(core_ws);
    if (err) {
        return err;
    }

    PDumperRecord *pdumper = (PDumperRecord *)(uintptr_t)job_ws->job_pdumper_pointer;

#if Libra1
    if (call && pdumper) {
        uint32_t strip_type = 0;
        if (reason == PDumperReason_SetDriver) {
            const uint8_t *cfg = (const uint8_t *)(uintptr_t)call->r4;
            strip_type = cfg ? (uint32_t)cfg[4] : 0u;
        } else {
            strip_type = call->r2 & 0xFFu;
        }
        uint32_t mask = 1u << strip_type;
        if ((pdumper->striptypemask & mask) == 0u) {
            extern const _kernel_oserror ErrorBlock_PDumperBadStrip;
            return XPDumper_LookupError(&ErrorBlock_PDumperBadStrip, "PDriverDP");
        }
    }
#endif

#if MakeUpCallsAtEntry
    {
        uint32_t r0 = UpCall_PDumperAction;
        uint32_t r1 = 0;
        XOS_UpCall(r0, r1, NULL);
    }
#endif

    err = call_pdumper_entry(pdumper, reason, call);

#if MakeUpCallsAtExit
    {
        uint32_t r0 = UpCall_PDumperAction;
        uint32_t r1 = 1u;
        if (err) {
            r1 |= 2u;
        }
        XOS_UpCall(r0, r1, NULL);
        if (r1 & 2u) {
            /* Preserve error if signalled. */
        }
    }
#endif

    _kernel_oserror *err2 = disableandcheckescapes(core_ws);
    return err ? err : err2;
}

/* ---- Sprite helpers ---- */

// The original falls into pass_spriteop, which sets Passthrough_Sprite.
Sprite::Selector myspriteop(JobWS *job_ws, Sprite::Id& name)
{
    return Sprite::Selector(job_ws->job_spritearea, name.name()); // all are currently strings.
}

// swap output to the sprite at the start of the job_currentbuffer sprite area
_kernel_oserror *redirect_output(JobWS *job_ws, CoreWS *core_ws)
{
    _kernel_oserror* err;
    Sprite::Area* spriteArea = job_ws->job_spritearea;

    // need to get redirection params in sprite pointer form for recognition by main code
    Sprite::Id* spriteId = job_ws->job_currentbuffer;

    if (spriteArea == nullptr) {
        // Get info about the system sprite area
        void* areaStart = nullptr;
        int areaSize, areaLimit;
        if ((err = OS::xreadDynamicArea(3, areaStart, areaSize, areaLimit)) != nullptr)
            return err;

        spriteArea = (Sprite::Area*)areaStart;
    }

    Sprite::ResolvedSelector resolved;
    Sprite::Selector selector(spriteArea, spriteId->name());

    {
        AutoPassthrough autoPT(*core_ws, Passthrough_Sprite);
        if ((err = selector.resolve(resolved)) != nullptr)
            return err;

        // swap output to sprite area
        
        // ...but first save the OS_SpriteOp regs (that I'm about to make) for interception code to spot.
        job_ws->core.jobspriteparams = OSSpriteOp::VDUContext(SpriteReason_SwitchOutputToSprite, resolved,
                                                              job_ws->job_VDUsavearea);

        if ((err = OSSpriteOp::xswitchOutputToSprite(resolved, job_ws->job_VDUsavearea, job_ws->job_savedVDUstate)) != nullptr)
            return err;
        
        // jobspriteparams contains the current VDUContext, for inteception to detect.
        // job_savedVDUstate contains the previous VDUContext, for restore_output_state to use.
    }

    if ((err = vdu_char(core_ws, 5)) != nullptr)
        return err;

    // we must invalidate ColourTrans's cache, as output bitmap is changing
    // (also done in PDriverDP.ManageJob: restore_output_state)

    return XColourTrans_InvalidateCache();
}

// Swap output away from our sprite.
_kernel_oserror *restore_output_state(JobWS *job_ws, CoreWS *core_ws)
{
    _kernel_oserror* err;

    if (job_ws->job_savedVDUstate.isUnset())
        return nullptr;

    {
        AutoPassthrough autoPT(*core_ws, Passthrough_Sprite);
        job_ws->job_savedVDUstate.restore();
    }

    job_ws->job_savedVDUstate.unset();

    // we must invalidate ColourTrans's cache, as output bitmap is changing
    // (also done in PDriverDP.Private2: redirect_output)
    return XColourTrans_InvalidateCache();
}

/* ---- Geometry helpers ---- */

void transform_point(const int32_t *matrix, int32_t x, int32_t y,
                     int32_t *out_x, int32_t *out_y) {
    if (!matrix) {
        if (out_x) {
            *out_x = x;
        }
        if (out_y) {
            *out_y = y;
        }
        return;
    }

    int64_t x_val = (int64_t)matrix[0] * x + (int64_t)matrix[2] * y;
    int64_t y_val = (int64_t)matrix[1] * x + (int64_t)matrix[3] * y;

    /* Convert from OS units * 2^16 to 1/72000 inch: multiply by 400 / 2^16. */
    int32_t x_out = (int32_t)((x_val * 400) >> 16);
    int32_t y_out = (int32_t)((y_val * 400) >> 16);

    if (out_x) {
        *out_x = x_out;
    }
    if (out_y) {
        *out_y = y_out;
    }
}

void update_limits(int32_t *limits, int32_t x, int32_t y) {
    if (!limits) {
        return;
    }
    if (x < limits[0]) {
        limits[0] = x;
    }
    if (x > limits[2]) {
        limits[2] = x;
    }
    if (y < limits[1]) {
        limits[1] = y;
    }
    if (y > limits[3]) {
        limits[3] = y;
    }
}

/* ---- Arithmetic helpers ---- */

void full_signed_multiply(int32_t a, int32_t b, int32_t *lo, int32_t *hi) {
    int64_t result = (int64_t)a * (int64_t)b;
    if (lo) {
        *lo = (int32_t)result;
    }
    if (hi) {
        *hi = (int32_t)(result >> 32);
    }
}

void full_multiply(uint32_t a, uint32_t b, uint32_t *lo, uint32_t *hi) {
    int64_t result = (int64_t)(int32_t)a * (int64_t)(uint32_t)b;
    if (lo) {
        *lo = (uint32_t)result;
    }
    if (hi) {
        *hi = (uint32_t)((uint64_t)result >> 32);
    }
}

void extended_divide(int32_t dividend_hi, int32_t dividend_lo,
                     uint32_t divisor, int32_t *quotient,
                     uint32_t *remainder) {
    if (divisor == 0) {
        if (quotient) {
            *quotient = 0;
        }
        if (remainder) {
            *remainder = 0;
        }
        return;
    }
    int64_t dividend = ((int64_t)dividend_hi << 32) | (uint32_t)dividend_lo;
    int64_t q = dividend / (int64_t)divisor;
    int64_t r = dividend % (int64_t)divisor;
    if (r < 0) {
        r += divisor;
        q -= 1;
    }
    if (quotient) {
        *quotient = (int32_t)q;
    }
    if (remainder) {
        *remainder = (uint32_t)r;
    }
}

void divide_and_scale(int32_t value, int32_t divisor, int32_t *out) {
    if (!out) {
        return;
    }
    if (divisor == 0) {
        *out = 0;
        return;
    }
    int32_t sign = (value < 0) ? -1 : 1;
    int64_t abs_val = (value < 0) ? -(int64_t)value : (int64_t)value;
    int64_t numerator = abs_val << 16;
    numerator += (divisor >> 1);
    int64_t q = numerator / divisor;
    *out = (int32_t)(sign * q);
}

/* ---- Square roots ---- */

uint32_t SquareRoot(uint32_t value) {
    uint64_t scaled = (uint64_t)value << 16;
    return BigSquareRoot((uint32_t)(scaled >> 32),
                         (uint32_t)(scaled & 0xFFFFFFFFu));
}

uint32_t BigSquareRoot(uint32_t hi, uint32_t lo) {
    uint64_t value = ((uint64_t)hi << 32) | lo;
    uint64_t res = 0;
    uint64_t bit = 1ull << 62;
    while (bit > value) {
        bit >>= 2;
    }
    while (bit != 0) {
        if (value >= res + bit) {
            value -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return (uint32_t)res;
}

/* ---- Rotation helpers ---- */

_kernel_oserror *copysprite_withrotate(JobWS *job_ws,
                                      CoreWS *core_ws,
                                      uint32_t sprite_ptr,
                                      int32_t rotation) {
    (void)job_ws;
    (void)core_ws;
    (void)sprite_ptr;
    (void)rotation;
    return NULL;
}
