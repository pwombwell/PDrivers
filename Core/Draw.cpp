#include "PDriver.h"
#include "Core/Draw.h"

#include "Colour.h"
#include "Constants.h"
#include "Error.h"
#include "Device.h"
#include "Job.h"
#include "MsgCode.h"
#include "Workspace.h"

#include "RLib/Error.h"

#include <stdio.h>

/* Error blocks from assembly. */
MAKE_INTERNAT_ERROR_BLOCK(PrintCantDrawPlot, "NoDPlot");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantThisFill, "NoFill");

static _kernel_oserror *intdraw_return(CoreWS& ws,
                                      _kernel_oserror *err) {
    _kernel_oserror *escape_err = disableandcheckescapes(ws);
    if (escape_err) {
        err = escape_err;
    }
    if (err) {
        err = makepersistenterror(ws, err);
    }
    return err;
}

static _kernel_oserror* intdraw_processpath(CoreWS& ws,
                                            DrawRegs *regs,
                                            int *pass_on)
{
    // This is a Draw_ProcessPath call. We can hand it on to the Draw module if
    // it isn't meant to produce screen output. Otherwise, we produce an error.
    uint32_t reason = regs->r7;
    uint32_t reason_minus_one = reason - 1;

    if (reason_minus_one > 1) {
        if (pass_on) {
            *pass_on = 1;
        }

        return nullptr;
    }

    _kernel_oserror* err;
    if ((err = checkpersistenterror(ws)) != nullptr)
        return err;

    err = LookupSingle(ws, ErrorBlock_PrintCantDrawPlot);
    err = makepersistenterror(ws, err);

    return err;
}

static _kernel_oserror* intdraw_fill(CoreWS& ws,
                                    DrawRegs *regs) {
    CoreJobWS& jobWS = *ws.currentws;
    _kernel_oserror *err;
    
    if ((err = checkpersistenterror(ws)) != nullptr)
        return err;

    uint32_t fill_style = 0;
    uint32_t selector = 0;
    uint32_t tmp = 0;
    const uint8_t *path = nullptr;
    const Draw::Matrix *matrix = nullptr;
    int32_t flatness = 0;

    if ((err = enableescapes(ws)) != nullptr)
        goto cleanup;

    if ((err = vdu5_flush(ws)) != nullptr)
        goto cleanup;

    fill_style = regs->r1;

#if PrinterDrawBit
    if (fill_style & (1u << 16)) {
        fill_style &= ~(1u << 16);
    } else
#endif
    {
        uint32_t rgb = 0;
        if (!gcol_lookupfg(disabled_vdu, &rgb, jobWS)) {
            err = nullptr;
            goto cleanup;
        }
        err = colour_setrealrgb(rgb, ws);
        if (err) {
            goto cleanup;
        }
    }

    selector = fill_style;
    if ((selector & ~0x3Eu) != 0u) {
        selector = 0x40u; /* 2_1000000: fake table entry */
    } else {
        selector &= 0x3Cu;
    }

    path = (const uint8_t *)(uintptr_t)regs->r0;
    matrix = (const Draw::Matrix *)(uintptr_t)regs->r2;
    flatness = (int32_t)regs->r3;
    switch (selector) {
    case 0x00u: /* 2_0000X0 */
        if (fill_style == 0u) {
            err = draw_interior(path, 0x30u, matrix, flatness, ws);
        }
        break;
    case 0x18u: /* 2_0110X0 */
        err = draw_boundaryonly(path, matrix, flatness, ws);
        break;
    case 0x20u: /* 2_1000X0 */
        err = draw_interiornobdry(path, fill_style, matrix, flatness, ws);
        break;
    case 0x30u: /* 2_1100X0 */
        err = draw_interior(path, fill_style, matrix, flatness, ws);
        break;
    case 0x38u: /* 2_1110X0 */
        err = draw_interiorwithbdry(path, fill_style, matrix, flatness, ws);
        break;
    case 0x3Cu: /* 2_1111X0 */
        err = plot_fillclipbox(ws);
        break;
    default:
        err = LookupSingle(ws, ErrorBlock_PrintCantThisFill);
        break;
    }

cleanup:
    err = intdraw_return(ws, err);
    if (err) {
        regs->r0 = (uint32_t)(uintptr_t)err;
    }
    return err;
}

static _kernel_oserror *intdraw_stroke(CoreWS& ws,
                                      DrawRegs *regs) {
    CoreJobWS& jobWS = *ws.currentws;
    _kernel_oserror *err = checkpersistenterror(ws);
    uint32_t fill_style = 0;
    uint32_t selector = 0;
    uint32_t tmp = 0;
    const uint8_t *path = nullptr;
    const Draw::Matrix *matrix = nullptr;
    int32_t flatness = 0;
    int32_t thickness = 0;
    const uint32_t *cap_join = nullptr;
    const uint32_t *dash = nullptr;
    if (err) {
        regs->r0 = (uint32_t)(uintptr_t)err;
        return err;
    }

    err = enableescapes(ws);
    if (err) {
        goto cleanup;
    }

    err = vdu5_flush(ws);
    if (err) {
        goto cleanup;
    }

    fill_style = regs->r1;

#if PrinterDrawBit
    if (fill_style & (1u << 16)) {
        fill_style &= ~(1u << 16);
    } else
#endif
    {
        uint32_t rgb = 0;
        if (!gcol_lookupfg(disabled_vdu, &rgb, jobWS)) {
            err = nullptr;
            goto cleanup;
        }
        err = colour_setrealrgb(rgb, ws);
        if (err) {
            goto cleanup;
        }
    }

    path = (const uint8_t *)(uintptr_t)regs->r0;
    matrix = (const Draw::Matrix *)(uintptr_t)regs->r2;
    flatness = (int32_t)regs->r3;
    thickness = (int32_t)regs->r4;
    cap_join = (const uint32_t *)(uintptr_t)regs->r5;
    dash = (const uint32_t *)(uintptr_t)regs->r6;
    if (thickness != 0) {
        selector = fill_style;
        if ((selector & ~0x8000003Cu) != 0u) {
            selector = 0x40u; /* 2_1000000: fake table entry */
        } else {
            selector &= 0x3Cu;
        }

        switch (selector) {
        case 0x00u: /* 2_000000 */
            err = draw_stroke(path, matrix, flatness, thickness, cap_join, dash, ws);
            break;
        case 0x20u: /* 2_100000 */
            err = draw_strokenobdry(path, matrix, flatness, thickness, cap_join, dash, ws);
            break;
        case 0x30u: /* 2_110000 */
            err = draw_stroke(path, matrix, flatness, thickness, cap_join, dash, ws);
            break;
        case 0x38u: /* 2_111000 */
            err = draw_strokewithbdry(path, matrix, flatness, thickness, cap_join, dash, ws);
            break;
        case 0x3Cu: /* 2_111100 */
            err = plot_fillclipbox(ws);
            break;
        default:
            err = LookupSingle(ws, ErrorBlock_PrintCantThisFill);
            break;
        }
    } else {
        selector = fill_style;
        if ((selector & ~0x8000003Fu) != 0u) {
            selector = 0x04u; /* 2_000100: invalid */
        } else {
            tmp = selector & 0x3Fu;
            if (tmp == 0u) {
                selector = 0x18u; /* default */
            } else {
                selector = tmp;
            }
            selector &= 0x0Cu;
        }

        switch (selector) {
        case 0x00u: /* 2_XX00XX */
            break;
        case 0x08u: /* 2_XX10XX */
            err = draw_thinstroke(path, matrix, flatness, dash, ws);
            break;
        case 0x0Cu: /* 2_XX11XX */
            err = plot_fillclipbox(ws);
            break;
        default:
            err = LookupSingle(ws, ErrorBlock_PrintCantThisFill);
            break;
        }
    }

cleanup:
    err = intdraw_return(ws, err);
    if (err) {
        regs->r0 = (uint32_t)(uintptr_t)err;
    }
    return err;
}

/*
 * The DrawV interception routine.
 */
_kernel_oserror *interceptdraw(CoreWS& ws,
                              DrawRegs *regs,
                              int *pass_on) {
    if (pass_on) {
        *pass_on = 0;
    }

    /* Is this Draw output we're not interested in? */
    if ((ws.passthrough & Passthrough_Draw) != 0u) {
        if (pass_on) {
            *pass_on = 1;
        }
        return nullptr;
    }

    /* Intercept but do precisely nothing if it is a counting pass. */
    if (ws.counting_pass != 0u) {
        return nullptr;
    }

    if (regs->r8 == DrawReas_Fill) {
        return intdraw_fill(ws, regs);
    }
    if (regs->r8 == DrawReas_Stroke) {
        return intdraw_stroke(ws, regs);
    }
    if (regs->r8 == DrawReas_ProcessPath) {
        return intdraw_processpath(ws, regs, pass_on);
    }

    if (pass_on) {
        *pass_on = 1;
    }
    return nullptr;
}
