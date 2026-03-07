#include "PDriver.h"
#include "Wrch.h"

#include <string.h>

#include "Colour.h"
#include "Constants.h"
#include "Device.h"
#include "Error.h"
#include "Job.h"
#include "MsgCode.h"
#include "Sprite.h"
#include "OS.h"
#include "Vdu5.h"
#include "Workspace.h"

#include "RLib/Error.h"

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

/* Vector number from Hdr/WrchV. */
extern const uint32_t WrchV;

/* Error blocks from assembly. */
MAKE_INTERNAT_ERROR_BLOCK(PrintCantPrinterVDU, "NoVDU");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantVDU4, "NoVDU4");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantModeChange, "NoModCh");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantThisVDU23, "NoVDU23");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantHorizFill, "NoHFill");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantFloodFill, "NoFFill");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantCopyMove, "NoBlkOp");
MAKE_INTERNAT_ERROR_BLOCK(PrintCantUndefPlot, "NoUPlot");
#if !DoFontSpriteVdu
MAKE_INTERNAT_ERROR_BLOCK(PrintCantFontSpriteVDU, "NoFSVDU");
#endif
#if DoFontSpriteVdu
DECLARE_INTERNAT_ERROR_BLOCK(FontTooLong);
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoCurrentSprite);
#endif

/* Helpers from other core modules. */
extern void broadcast_vdu5_changed(CoreWS& ws, uint32_t code);

typedef struct WrchContext {
    CoreWS& ws;
    CoreJobWS *core_job_ws;
    int32_t handle;
} WrchContext;

typedef _kernel_oserror *(*PlotFn)(int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreWS& ws);

typedef struct PlotDispatch {
    PlotFn fn;
    const ErrorView *err;
} PlotDispatch;

static int32_t wrch_horizontalcharorg(const CoreJobWS *core_job_ws,
                                      uint8_t cursorcontrol);
static int32_t wrch_verticalcharorg(const CoreJobWS *core_job_ws,
                                    uint8_t cursorcontrol);

static _kernel_oserror *wrch_return(WrchContext *ctx, _kernel_oserror *err) {
    _kernel_oserror *escape_err = disableandcheckescapes(ctx->ws);
    if (escape_err) {
        err = escape_err;
    }
    if (err) {
        err = makepersistenterror(ctx->ws, err);
    }
    return err;
}

static uint8_t *wrch_queue_end(CoreJobWS *core_job_ws) {
    return core_job_ws->wrchqueue + sizeof(core_job_ws->wrchqueue);
}

static uint32_t wrch_queue_word(const CoreJobWS *core_job_ws,
                                size_t offset_from_end) {
    uint32_t word = 0;
    const uint8_t *end = core_job_ws->wrchqueue + sizeof(core_job_ws->wrchqueue);
    memcpy(&word, end - offset_from_end, sizeof(word));
    return word;
}

static void wrch_autoadvance(CoreJobWS *core_job_ws) {
    core_job_ws->oldpoint[0] += core_job_ws->vdu5autoadvance[0];
    core_job_ws->oldpoint[1] += core_job_ws->vdu5autoadvance[1];
}

static void wrch_updatecursor(CoreJobWS *core_job_ws,
                              int32_t dx,
                              int32_t dy) {
    core_job_ws->oldpoint[0] += dx;
    core_job_ws->oldpoint[1] += dy;
}

static void wrch_tabcursor_common(CoreJobWS *core_job_ws,
                                  uint8_t tabx,
                                  uint8_t taby) {
    int32_t base_x = wrch_horizontalcharorg(core_job_ws,
                                            core_job_ws->cursorcontrol);
    int32_t base_y = wrch_verticalcharorg(core_job_ws,
                                          core_job_ws->cursorcontrol);
    int32_t x = base_x +
        core_job_ws->vdu5charadvance[0] * (int32_t)tabx +
        core_job_ws->vdu5lineadvance[0] * (int32_t)taby;
    int32_t y = base_y +
        core_job_ws->vdu5charadvance[1] * (int32_t)tabx +
        core_job_ws->vdu5lineadvance[1] * (int32_t)taby;
    core_job_ws->oldpoint[0] = x;
    core_job_ws->oldpoint[1] = y;
}

static int32_t wrch_horizontalcharorg(const CoreJobWS *core_job_ws,
                                      uint8_t cursorcontrol) {
    int32_t x;
    if ((cursorcontrol & 0x02u) == 0u) {
        x = core_job_ws->graphicswindow[0];
    } else {
        x = core_job_ws->graphicswindow[2];
        x -= core_job_ws->vdu5charsize[0];
    }
    return x;
}

static int32_t wrch_verticalcharorg(const CoreJobWS *core_job_ws,
                                    uint8_t cursorcontrol) {
    int32_t pixel = 1;
    pixel <<= core_job_ws->screenVars.curryeig;
    int32_t y;
    if ((cursorcontrol & 0x04u) == 0u) {
        y = core_job_ws->graphicswindow[3];
        y -= pixel;
    } else {
        y = core_job_ws->graphicswindow[1];
        y -= pixel;
        y += core_job_ws->vdu5charsize[1];
    }
    return y;
}

static _kernel_oserror *wrch_passdownchar(WrchContext *ctx, uint8_t ch) {
    /* In assembler this uses saved vector params. In C, approximate using
     * with passthrough set to avoid recursion. */
    uint8_t old_passthrough = ctx->ws.passthrough;
    ctx->ws.passthrough |= (uint8_t)Passthrough_Wrch;


    // FIXME: NYI

    ctx->ws.passthrough = old_passthrough;
    return nullptr; //err;
}

static _kernel_oserror *wrch_passdownstring(WrchContext *ctx,
                                           const uint8_t *str,
                                           uint32_t length) {
    for (uint32_t i = 0; i < length; ++i) {
        _kernel_oserror *err = wrch_passdownchar(ctx, str[i]);
        if (err) {
            return err;
        }
    }
    return nullptr;
}

static _kernel_oserror *wrch_passcontrolseq(WrchContext *ctx, uint8_t initial);
static _kernel_oserror *wrch_controlsequence(WrchContext *ctx, uint8_t initial);

static _kernel_oserror *wrch_noprintercontrol(WrchContext *ctx) {
    return LookupSingle(ctx->ws, ErrorBlock_PrintCantPrinterVDU);
}

static _kernel_oserror *wrch_noVDU4chars(WrchContext *ctx) {
    return LookupSingle(ctx->ws, ErrorBlock_PrintCantVDU4);
}

static void wrch_enable(CoreJobWS *core_job_ws) {
    core_job_ws->disabled &= (uint8_t)~disabled_vdu;
}

static void wrch_disable(CoreJobWS *core_job_ws) {
    core_job_ws->disabled |= (uint8_t)disabled_vdu;
}

static void wrch_backspace(CoreJobWS *core_job_ws) {
    wrch_updatecursor(core_job_ws,
                      -core_job_ws->vdu5charadvance[0],
                      -core_job_ws->vdu5charadvance[1]);
}

static void wrch_forwardspace(CoreJobWS *core_job_ws) {
    wrch_updatecursor(core_job_ws,
                      core_job_ws->vdu5charadvance[0],
                      core_job_ws->vdu5charadvance[1]);
}

static void wrch_linefeed(CoreJobWS *core_job_ws) {
    wrch_updatecursor(core_job_ws,
                      core_job_ws->vdu5lineadvance[0],
                      core_job_ws->vdu5lineadvance[1]);
}

static void wrch_lineback(CoreJobWS *core_job_ws) {
    wrch_updatecursor(core_job_ws,
                      -core_job_ws->vdu5lineadvance[0],
                      -core_job_ws->vdu5lineadvance[1]);
}

static _kernel_oserror *wrch_clearbox(WrchContext *ctx) {
    uint32_t rgb = 0;
    if (!gcol_lookupbg(0u, &rgb, *ctx->core_job_ws)) {
        return nullptr;
    }
    _kernel_oserror *err = colour_setrealrgb(rgb, ctx->ws);
    if (err) {
        return err;
    }
    return plot_fillclipbox(ctx->ws);
}

static void wrch_carriagereturn(CoreJobWS *core_job_ws) {
    uint8_t cursorcontrol = core_job_ws->cursorcontrol;
    if ((cursorcontrol & 0x08u) != 0u) {
        core_job_ws->oldpoint[1] = wrch_verticalcharorg(core_job_ws,
                                                        cursorcontrol);
    } else {
        core_job_ws->oldpoint[0] = wrch_horizontalcharorg(core_job_ws,
                                                          cursorcontrol);
    }
}

static void wrch_setgcol(CoreJobWS *core_job_ws, uint8_t colour,
                         uint8_t action) {
    uint32_t* mode = &core_job_ws->screenVars.fgmode;
    uint8_t* gcol = (uint8_t *)&core_job_ws->screenVars.fggcol;
    if ((colour & 0x80u) != 0u) {
        colour &= 0x7Fu;
        mode = &core_job_ws->screenVars.bgmode;
        gcol = (uint8_t *)&core_job_ws->screenVars.bggcol;
    }

    *mode = (int32_t)action;
    gcol[1] = colour;
    gcol[3] = 0;
}

static _kernel_oserror *wrch_nomodechanges(WrchContext *ctx) {
    return LookupSingle(ctx->ws, ErrorBlock_PrintCantModeChange);
}

static _kernel_oserror *wrch_cannothandlevdu23(WrchContext *ctx) {
    return LookupSingle(ctx->ws, ErrorBlock_PrintCantThisVDU23);
}

static _kernel_oserror *wrch_delete(WrchContext *ctx) {
    uint32_t rgb = 0;
    if (!gcol_lookupbg(0u, &rgb, *ctx->core_job_ws)) {
        return nullptr;
    }

    _kernel_oserror *err = colour_setrealrgb(rgb, ctx->ws);
    if (err) {
        return err;
    }

    int32_t dx = ctx->core_job_ws->vdu5autoadvance[0];
    int32_t dy = ctx->core_job_ws->vdu5autoadvance[1];
    int32_t x = ctx->core_job_ws->oldpoint[0] - dx;
    int32_t y = ctx->core_job_ws->oldpoint[1] - dy;
    ctx->core_job_ws->oldpoint[0] = x;
    ctx->core_job_ws->oldpoint[1] = y;

    int32_t pixel = 1;
    pixel <<= ctx->core_job_ws->screenVars.curryeig;
    y += pixel;

    x += ctx->core_job_ws->origin[0];
    y += ctx->core_job_ws->origin[1];

    x -= ctx->core_job_ws->usersoffset[0];
    y -= ctx->core_job_ws->usersoffset[1];

    return vdu5_delete(x, y, ctx->ws);
}

static _kernel_oserror *wrch_passcontrolseq(WrchContext *ctx, uint8_t initial) {
    _kernel_oserror *err = wrch_passdownchar(ctx, initial);
    if (err) {
        return err;
    }

    static const uint8_t wrch_lengths[] = {
        0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 1, 2, 5, 0, 0, 1, 9, 8, 5, 0, 0, 4, 4, 0, 2
    };

    if (initial < ARRAY_SIZE(wrch_lengths)) {
        uint8_t length = wrch_lengths[initial];
        if (length != 0u) {
            const uint8_t *queue_end = wrch_queue_end(ctx->core_job_ws);
            const uint8_t *start = queue_end - length;
            err = wrch_passdownstring(ctx, start, length);
        }
    }
    return err;
}

static _kernel_oserror *wrch_setdotpattern(WrchContext *ctx) {
    const uint8_t *queue_end = wrch_queue_end(ctx->core_job_ws);
    memcpy(ctx->core_job_ws->dottedpattern, queue_end - 8,
           sizeof(ctx->core_job_ws->dottedpattern));
    return nullptr;
}

static _kernel_oserror *wrch_setcursorcontrol(WrchContext *ctx) {
    _kernel_oserror *err = vdu5_flush(ctx->ws);
    if (err) {
        return err;
    }

    uint8_t *queue_end = wrch_queue_end(ctx->core_job_ws);
    uint8_t cursorcontrol = ctx->core_job_ws->cursorcontrol;
    cursorcontrol &= queue_end[-7];
    cursorcontrol ^= queue_end[-8];
    cursorcontrol |= 0x40u;
    ctx->core_job_ws->cursorcontrol = cursorcontrol;

    adjustvdu5advances(ctx->core_job_ws);
    return nullptr;
}

static _kernel_oserror *wrch_setfgtint(WrchContext *ctx) {
    uint8_t *queue_end = wrch_queue_end(ctx->core_job_ws);
    ((uint8_t *)&ctx->core_job_ws->screenVars.fggcol)[0] = queue_end[-7];
    return nullptr;
}

static _kernel_oserror *wrch_setbgtint(WrchContext *ctx) {
    uint8_t *queue_end = wrch_queue_end(ctx->core_job_ws);
    ((uint8_t *)&ctx->core_job_ws->screenVars.bggcol)[0] = queue_end[-7];
    return nullptr;
}

static _kernel_oserror *wrch_changecharsize(WrchContext *ctx) {
    _kernel_oserror *err = vdu5_flush(ctx->ws);
    if (err) {
        return err;
    }

    uint32_t word0 = wrch_queue_word(ctx->core_job_ws, 8);
    uint32_t word1 = wrch_queue_word(ctx->core_job_ws, 4);

    uint32_t x = word0 >> 16;
    uint32_t y = word1 & 0xFFFFu;

    uint32_t xeig = ctx->core_job_ws->screenVars.currxeig;
    uint32_t yeig = ctx->core_job_ws->screenVars.curryeig;
    x <<= xeig;
    y <<= yeig;

    uint8_t *queue_end = wrch_queue_end(ctx->core_job_ws);
    uint8_t flags = queue_end[-7];

    if ((flags & 0x02u) != 0u) {
        ctx->core_job_ws->vdu5charsize[0] = (int32_t)x;
        ctx->core_job_ws->vdu5charsize[1] = (int32_t)y;
    }
    if ((flags & 0x04u) != 0u) {
        ctx->core_job_ws->vdu5charspace[0] = (int32_t)x;
        ctx->core_job_ws->vdu5charspace[1] = (int32_t)y;
    }

    adjustvdu5advances(ctx->core_job_ws);
    return nullptr;
}

static _kernel_oserror *wrch_vdu23_17(WrchContext *ctx) {
    uint8_t *queue_end = wrch_queue_end(ctx->core_job_ws);
    uint8_t reason = queue_end[-8];

    switch (reason) {
    case 0:
    case 1:
    case 5:
        return nullptr;
    case 2:
        return wrch_setfgtint(ctx);
    case 3:
        return wrch_setbgtint(ctx);
    case 4:
        return wrch_passcontrolseq(ctx, 23);
    case 6:
        return wrch_passcontrolseq(ctx, 23);
    case 7:
        return wrch_changecharsize(ctx);
    default:
        return wrch_cannothandlevdu23(ctx);
    }
}

#if DoFontSpriteVdu
/* Font/sprite VDU 23 handlers are not yet fully ported. */
#endif

static _kernel_oserror *wrch_vdu23(WrchContext *ctx) {
    uint8_t *queue_end = wrch_queue_end(ctx->core_job_ws);
    uint8_t reason = queue_end[-9];

    if (reason >= 32u) {
        broadcast_vdu5_changed(ctx->ws, reason);
        return wrch_passcontrolseq(ctx, 23);
    }

    switch (reason) {
    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 9:
    case 10:
    case 11:
    case 12:
    case 13:
    case 14:
    case 15:
        return wrch_passcontrolseq(ctx, 23);
    case 6:
        return wrch_setdotpattern(ctx);
    case 7:
    case 8:
    case 18:
    case 19:
    case 20:
    case 21:
    case 22:
    case 23:
    case 24:
    case 28:
    case 29:
    case 30:
    case 31:
        return wrch_cannothandlevdu23(ctx);
    case 16:
        return wrch_setcursorcontrol(ctx);
    case 17:
        return wrch_vdu23_17(ctx);
#if DoFontSpriteVdu
    case 25:
    case 26:
    case 27:
        /* TODO: font/sprite VDU 23 handlers. */
        return wrch_cannothandlevdu23(ctx);
#else
    case 25:
    case 26:
    case 27:
        return LookupSingle(ctx->ws, ErrorBlock_PrintCantFontSpriteVDU);
#endif
    default:
        return wrch_cannothandlevdu23(ctx);
    }
}

static _kernel_oserror *wrch_setclipbox(WrchContext *ctx) {
    uint32_t lower = wrch_queue_word(ctx->core_job_ws, 8);
    int32_t left = (int16_t)(lower & 0xFFFFu);
    int32_t bottom = (int16_t)(lower >> 16);

    uint32_t upper = wrch_queue_word(ctx->core_job_ws, 4);
    int32_t right = (int16_t)(upper & 0xFFFFu);
    int32_t top = (int16_t)(upper >> 16);

    left += ctx->core_job_ws->origin[0];
    bottom += ctx->core_job_ws->origin[1];
    right += ctx->core_job_ws->origin[0];
    top += ctx->core_job_ws->origin[1];

    right += 1;
    top += 1;

    ctx->core_job_ws->graphicswindow[0] = left;
    ctx->core_job_ws->graphicswindow[1] = bottom;
    ctx->core_job_ws->graphicswindow[2] = right;
    ctx->core_job_ws->graphicswindow[3] = top;

    left -= ctx->core_job_ws->usersoffset[0];
    bottom -= ctx->core_job_ws->usersoffset[1];
    right -= ctx->core_job_ws->usersoffset[0];
    top -= ctx->core_job_ws->usersoffset[1];

    return pagebox_setnewbox(left, bottom, right, top, ctx->ws);
}

#if DoFontSpriteVdu
static _kernel_oserror *wrch_plot_fontcall_dispatch(int32_t x2, int32_t y2,
                                                   int32_t x1, int32_t y1,
                                                   int32_t x0, int32_t y0,
                                                   CoreWS& ws) {
    (void)x2;
    (void)y2;
    (void)x1;
    (void)y1;
    (void)x0;
    (void)y0;
    CoreJobWS *core_job_ws = ws.currentws;
    uint8_t *queue_end = wrch_queue_end(core_job_ws);
    uint8_t plot_type = queue_end[-5];
    core_job_ws->doingfontplot = (uint8_t)(plot_type | 0x10u);
    core_job_ws->fontplotseqlen = 0;
    return nullptr;
}

static _kernel_oserror *wrch_plot_spritecall_dispatch(int32_t x2, int32_t y2,
                                                     int32_t x1, int32_t y1,
                                                     int32_t x0, int32_t y0,
                                                     CoreWS& ws) {
    (void)x2;
    (void)y2;
    (void)x1;
    (void)y1;
    (void)x0;
    (void)y0;
    CoreJobWS *core_job_ws = ws.currentws;
    uint8_t *queue_end = wrch_queue_end(core_job_ws);
    uint8_t plot_type = queue_end[-5];
    uint8_t action = (uint8_t)(plot_type & 0x03u);
    if (action == 0u) {
        return nullptr;
    }

    uint32_t r0 = core_job_ws->currentsprite[0];
    uint32_t r1 = core_job_ws->currentsprite[1];
    uint32_t r2 = core_job_ws->currentsprite[2];

    if (r0 == 0u) {
        return LookupSingle(ws, ErrorBlock_PrintNoCurrentSprite);
    }

    if (action == 2u) {
        return nullptr;
    }

    uint32_t r5;
    if (action > 2u) {
        r0 += SpriteReason_PlotMask;
        r5 = (uint32_t)core_job_ws->bgmode;
    } else {
        r0 += SpriteReason_PutSprite;
        r5 = (uint32_t)core_job_ws->fgmode;
    }

    uint32_t r3 = 0;
    uint32_t r4 = 0;
    uint32_t r6 = 0;
    uint32_t r7 = 0;
    return XOS_SpriteOp(&r0, &r1, &r2, &r3, &r4, &r5, &r6, &r7);
}
#endif

static _kernel_oserror *wrch_plot_dispatch_error(CoreWS& ws,
                                                const ErrorView& err_block) {
    return LookupSingle(ws, err_block);
}

#define ERRVIEW_PTR(e) ((const ErrorView *)&(e))

static const PlotDispatch wrch_plot_dispatch[] = {
    { plot_linebothends, nullptr },        /* 0 */
    { plot_linestartonly, nullptr },       /* 1 */
#if RealDottedLines
    { plot_dottedbothends, nullptr },      /* 2 */
    { plot_dottedstartonly, nullptr },     /* 3 */
#else
    { plot_linebothends, nullptr },        /* 2 */
    { plot_linestartonly, nullptr },       /* 3 */
#endif
    { plot_lineendonly, nullptr },         /* 4 */
    { plot_linenoends, nullptr },          /* 5 */
#if RealDottedLines
    { plot_dottedendonly, nullptr },       /* 6 */
    { plot_dottednoends, nullptr },        /* 7 */
#else
    { plot_lineendonly, nullptr },         /* 6 */
    { plot_linenoends, nullptr },          /* 7 */
#endif
    { plot_point, nullptr },               /* 8 */
    { nullptr, ERRVIEW_PTR(ErrorBlock_PrintCantHorizFill) }, /* 9 */
    { plot_triangle, nullptr },            /* 10 */
    { nullptr, ERRVIEW_PTR(ErrorBlock_PrintCantHorizFill) }, /* 11 */
    { plot_rectangle, nullptr },           /* 12 */
    { nullptr, ERRVIEW_PTR(ErrorBlock_PrintCantHorizFill) }, /* 13 */
    { plot_parallelogram, nullptr },       /* 14 */
    { nullptr, ERRVIEW_PTR(ErrorBlock_PrintCantHorizFill) }, /* 15 */
    { nullptr, ERRVIEW_PTR(ErrorBlock_PrintCantFloodFill) }, /* 16 */
    { nullptr, ERRVIEW_PTR(ErrorBlock_PrintCantFloodFill) }, /* 17 */
    { plot_strokecircle, nullptr },        /* 18 */
    { plot_fillcircle, nullptr },          /* 19 */
    { plot_strokearc, nullptr },           /* 20 */
    { plot_fillchord, nullptr },           /* 21 */
    { plot_fillsector, nullptr },          /* 22 */
    { nullptr, ERRVIEW_PTR(ErrorBlock_PrintCantCopyMove) },  /* 23 */
    { plot_strokeellipse, nullptr },       /* 24 */
    { plot_fillellipse, nullptr },         /* 25 */
#if DoFontSpriteVdu
    { wrch_plot_fontcall_dispatch, nullptr }, /* 26 */
#else
    { nullptr, ERRVIEW_PTR(ErrorBlock_PrintCantFontSpriteVDU) }, /* 26 */
#endif
    { nullptr, ERRVIEW_PTR(ErrorBlock_PrintCantUndefPlot) }, /* 27 */
    { nullptr, ERRVIEW_PTR(ErrorBlock_PrintCantUndefPlot) }, /* 28 */
#if DoFontSpriteVdu
    { wrch_plot_spritecall_dispatch, nullptr }, /* 29 */
#else
    { nullptr, ERRVIEW_PTR(ErrorBlock_PrintCantFontSpriteVDU) }, /* 29 */
#endif
    { nullptr, ERRVIEW_PTR(ErrorBlock_PrintCantUndefPlot) }, /* 30 */
    { nullptr, ERRVIEW_PTR(ErrorBlock_PrintCantUndefPlot) }  /* 31 */
};

static _kernel_oserror *wrch_plot(WrchContext *ctx) {
    uint8_t *queue_end = wrch_queue_end(ctx->core_job_ws);
    uint8_t plot_type = queue_end[-5];
    uint32_t rgb = 0;
    int want_background = 0;
    _kernel_oserror *err = nullptr;

    if (plot_type == 0xB8u || plot_type == 0xBCu) {
        plot_type &= (uint8_t)~0xF8u;
    }

    uint32_t group = (uint32_t)plot_type >> 3;
    if (group >= ARRAY_SIZE(wrch_plot_dispatch)) {
        return wrch_plot_dispatch_error(ctx->ws,
                                        ErrorBlock_PrintCantUndefPlot);
    }

    PlotDispatch dispatch = wrch_plot_dispatch[group];
    if (dispatch.err != nullptr) {
        return wrch_plot_dispatch_error(ctx->ws, *dispatch.err);
    }

    uint32_t word = wrch_queue_word(ctx->core_job_ws, 4);
    int32_t x2 = (int16_t)(word & 0xFFFFu);
    int32_t y2 = (int16_t)(word >> 16);

    if ((plot_type & 0x04u) == 0u) {
        x2 += ctx->core_job_ws->oldpoint[0];
        y2 += ctx->core_job_ws->oldpoint[1];
    } else {
        x2 += ctx->core_job_ws->origin[0];
        y2 += ctx->core_job_ws->origin[1];
    }

    ctx->core_job_ws->thispoint[0] = x2;
    ctx->core_job_ws->thispoint[1] = y2;

    int32_t x1 = ctx->core_job_ws->oldpoint[0];
    int32_t y1 = ctx->core_job_ws->oldpoint[1];
    int32_t x0 = ctx->core_job_ws->olderpoint[0];
    int32_t y0 = ctx->core_job_ws->olderpoint[1];

    int32_t offset_x = ctx->core_job_ws->usersoffset[0];
    int32_t offset_y = ctx->core_job_ws->usersoffset[1];
    x2 -= offset_x;
    y2 -= offset_y;
    x1 -= offset_x;
    y1 -= offset_y;
    x0 -= offset_x;
    y0 -= offset_y;

    uint32_t colour_type = plot_type & 0x03u;
    if (colour_type == 0u || colour_type == 2u) {
        goto normal_return;
    }

    want_background = (colour_type == 3u);
    if (!gcol_lookupfgorbg(want_background, 0u, &rgb, *ctx->core_job_ws)) {
        goto normal_return;
    }

    err = colour_setrealrgb(rgb, ctx->ws);
    if (err) {
        return err;
    }

    err = dispatch.fn(x2, y2, x1, y1, x0, y0, ctx->ws);
    if (err) {
        return err;
    }

normal_return:
#if DoFontSpriteVdu
    if (ctx->core_job_ws->doingfontplot == 0u)
#endif
    {
        int32_t new_x = ctx->core_job_ws->thispoint[0];
        int32_t new_y = ctx->core_job_ws->thispoint[1];
        int32_t old_x = ctx->core_job_ws->oldpoint[0];
        int32_t old_y = ctx->core_job_ws->oldpoint[1];
        int32_t older_x = ctx->core_job_ws->olderpoint[0];
        int32_t older_y = ctx->core_job_ws->olderpoint[1];

        ctx->core_job_ws->oldpoint[0] = new_x;
        ctx->core_job_ws->oldpoint[1] = new_y;
        ctx->core_job_ws->olderpoint[0] = old_x;
        ctx->core_job_ws->olderpoint[1] = old_y;
        ctx->core_job_ws->oldestpoint[0] = older_x;
        ctx->core_job_ws->oldestpoint[1] = older_y;
    }

    return nullptr;
}

static _kernel_oserror *wrch_controlsequence(WrchContext *ctx,
                                            uint8_t initial) {
    _kernel_oserror *err = vdu5_flush(ctx->ws);
    if (err) {
        return err;
    }

    if ((ctx->core_job_ws->disabled & disabled_vdu) != 0u &&
        initial != 6u) {
        return nullptr;
    }

    switch (initial) {
    case 0:
        return nullptr;
    case 1:
    case 2:
        return wrch_noprintercontrol(ctx);
    case 3:
        return nullptr;
    case 4:
        return wrch_noVDU4chars(ctx);
    case 5:
        return nullptr;
    case 6:
        wrch_enable(ctx->core_job_ws);
        return nullptr;
    case 7:
        return wrch_passcontrolseq(ctx, initial);
    case 8:
        wrch_backspace(ctx->core_job_ws);
        return nullptr;
    case 9:
        wrch_forwardspace(ctx->core_job_ws);
        return nullptr;
    case 10:
        wrch_linefeed(ctx->core_job_ws);
        return nullptr;
    case 11:
        wrch_lineback(ctx->core_job_ws);
        return nullptr;
    case 12:
        return wrch_clearbox(ctx);
    case 13:
        wrch_carriagereturn(ctx->core_job_ws);
        return nullptr;
    case 14:
    case 15:
        return nullptr;
    case 16:
        return wrch_clearbox(ctx);
    case 17:
        return nullptr;
    case 18: {
        uint8_t *queue_end = wrch_queue_end(ctx->core_job_ws);
        wrch_setgcol(ctx->core_job_ws, queue_end[-1], queue_end[-2]);
        return nullptr;
    }
    case 19:
    case 20:
        return wrch_passcontrolseq(ctx, initial);
    case 21:
        wrch_disable(ctx->core_job_ws);
        return nullptr;
    case 22:
        return wrch_nomodechanges(ctx);
    case 23:
        return wrch_vdu23(ctx);
    case 24:
        return wrch_setclipbox(ctx);
    case 25:
        return wrch_plot(ctx);
    case 26:
        return wrch_defaultbox(ctx->ws);
    case 27:
    case 28:
        return nullptr;
    case 29: {
        uint32_t word = wrch_queue_word(ctx->core_job_ws, 4);
        ctx->core_job_ws->origin[0] = (int16_t)(word & 0xFFFFu);
        ctx->core_job_ws->origin[1] = (int16_t)(word >> 16);
        return nullptr;
    }
    case 30:
        wrch_tabcursor_common(ctx->core_job_ws, 0, 0);
        return nullptr;
    case 31: {
        uint8_t *queue_end = wrch_queue_end(ctx->core_job_ws);
        uint8_t tabx = queue_end[-2];
        uint8_t taby = queue_end[-1];
        wrch_tabcursor_common(ctx->core_job_ws, tabx, taby);
        return nullptr;
    }
    case 32:
        return wrch_delete(ctx);
    default:
        return nullptr;
    }
}

_kernel_oserror *wrch_defaultbox(CoreWS& ws) {
    WrchContext ctx;
    ctx.ws = ws;
    ctx.core_job_ws = ws.currentws;
    ctx.handle = (int32_t)ws.currenthandle;

    ctx.core_job_ws->origin[0] = 0;
    ctx.core_job_ws->origin[1] = 0;
    ctx.core_job_ws->thispoint[0] = 0;
    ctx.core_job_ws->thispoint[1] = 0;
    ctx.core_job_ws->oldpoint[0] = 0;
    ctx.core_job_ws->oldpoint[1] = 0;
    ctx.core_job_ws->olderpoint[0] = 0;
    ctx.core_job_ws->olderpoint[1] = 0;
    ctx.core_job_ws->oldestpoint[0] = 0;
    ctx.core_job_ws->oldestpoint[1] = 0;

    int32_t left = ctx.core_job_ws->usersoffset[0];
    int32_t bottom = ctx.core_job_ws->usersoffset[1];
    int32_t right = ctx.core_job_ws->usersbox[0] + left;
    int32_t top = ctx.core_job_ws->usersbox[1] + bottom;

    int32_t xshift = (int32_t)ctx.core_job_ws->screenVars.currxeig;
    int32_t yshift = (int32_t)ctx.core_job_ws->screenVars.curryeig;
    left = (left >> xshift) << xshift;
    bottom = (bottom >> yshift) << yshift;
    right = (right >> xshift) << xshift;
    top = (top >> yshift) << yshift;

    ctx.core_job_ws->graphicswindow[0] = left;
    ctx.core_job_ws->graphicswindow[1] = bottom;
    ctx.core_job_ws->graphicswindow[2] = right;
    ctx.core_job_ws->graphicswindow[3] = top;

    return pagebox_setmaxbox(ctx.ws);
}

_kernel_oserror *wrch_selectsprite(CoreWS& ws,
                                  const void *sprite_area,
                                  const void *sprite_name) {
    (void)sprite_area;
    (void)sprite_name;
#if DoFontSpriteVdu
    (void)ws;
    /* TODO: still to be implemented. */
    return nullptr;
#else
    return LookupSingle(ws, ErrorBlock_PrintCantFontSpriteVDU);
#endif
}

_kernel_oserror *interceptwrch(CoreWS& ws, uint8_t ch) {
    /* Is this VDU output we're not interested in? */
    if ((ws.passthrough & Passthrough_Wrch) != 0u) {
        return nullptr;
    }

    /* intercept but do precisely nothing if it is a counting pass */
    if (ws.counting_pass != 0u) {
        return nullptr;
    }

    WrchContext ctx;
    ctx.ws = ws;
    ctx.core_job_ws = ws.currentws;
    ctx.handle = (int32_t)ws.currenthandle;

    _kernel_oserror *err = checkpersistenterror(ws);
    if (err) {
        return err;
    }

    err = enableescapes(ws);
    if (err) {
        return wrch_return(&ctx, err);
    }

    CoreJobWS *core_job_ws = ctx.core_job_ws;

    if (core_job_ws->wrchqueuepos != 0u) {
        uint8_t pos = core_job_ws->wrchqueuepos;
        uint8_t *queue_end = wrch_queue_end(core_job_ws);
        queue_end[-pos] = ch;
        pos--;
        core_job_ws->wrchqueuepos = pos;
        if (pos == 0u) {
            uint8_t initial = core_job_ws->wrchinitchar;
            err = wrch_controlsequence(&ctx, initial);
        }
        return wrch_return(&ctx, err);
    }

    if (ch < 32u) {
        static const uint8_t wrch_lengths[] = {
            0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
            0, 1, 2, 5, 0, 0, 1, 9, 8, 5, 0, 0, 4, 4, 0, 2
        };
        uint8_t length = wrch_lengths[ch];
        if (length != 0u) {
            core_job_ws->wrchinitchar = ch;
            core_job_ws->wrchqueuepos = length;
            return wrch_return(&ctx, nullptr);
        }
        err = wrch_controlsequence(&ctx, ch);
        return wrch_return(&ctx, err);
    }

    if (ch == 127u) {
        err = wrch_controlsequence(&ctx, 32u);
        return wrch_return(&ctx, err);
    }

    /* This is a text character. First set the correct colour. */
    uint32_t rgb = 0;
    if (!gcol_lookupfg(0u, &rgb, *core_job_ws)) {
        wrch_autoadvance(core_job_ws);
        return wrch_return(&ctx, nullptr);
    }

    err = colour_setrealrgb(rgb, ctx.ws);
    if (err) {
        return wrch_return(&ctx, err);
    }

    /* Calculate the top left corner of the character. */
    int32_t pixel = 1;
    pixel <<= core_job_ws->screenVars.curryeig;

    int32_t x = core_job_ws->oldpoint[0];
    int32_t y = core_job_ws->oldpoint[1] + pixel;

    x += core_job_ws->origin[0];
    y += core_job_ws->origin[1];

    x -= core_job_ws->usersoffset[0];
    y -= core_job_ws->usersoffset[1];

    err = vdu5_char(ch, x, y, ctx.ws);
    if (err) {
        return wrch_return(&ctx, err);
    }

    wrch_autoadvance(core_job_ws);
    return wrch_return(&ctx, nullptr);
}
