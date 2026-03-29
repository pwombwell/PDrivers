#include "PDriver.h"
#include "Wrch.h"

#include <string.h>

#include "Colour.h"
#include "Constants.h"
#include "Device.h"
#include "Error.h"
#include "Job.h"
#include "MsgCode.h"
#include "OS.h"
#include "Vdu5.h"
#include "Workspace.h"

#include "RLib/OS/Error.h"

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

/* Vector number from Hdr/WrchV. */
extern const uint32_t WrchV;

/* Helpers from other core modules. */
extern void broadcast_vdu5_changed(CoreWS& ws, uint32_t code);

typedef MyError (*PlotFn)(int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreWS& ws);

typedef struct PlotDispatch {
    PlotFn fn;
    const OS::ErrorView *err;
} PlotDispatch;

static int32_t wrch_horizontalcharorg(const CoreJobWS *core_job_ws,
                                      uint8_t cursorcontrol);
static int32_t wrch_verticalcharorg(const CoreJobWS *core_job_ws,
                                    uint8_t cursorcontrol);

VectorReturn InterceptWrch::finish(VectorReturn ret)
{
    MyError escapeErr = m_ws.m_escapeState.disableAndCheck();
    if (escapeErr)
        ret = escapeErr;

    if (ret.isError())
        ret = m_job.makePersistentError(ret.toError(), m_ws);

    return ret;
}

static uint8_t *wrch_queue_end(CoreJobWS& job)
{
    return job.wrch().queueEnd();
}

static uint32_t wrch_queue_word(const CoreJobWS& job,
                                size_t offset_from_end) {
    return job.wrch().queueWord(offset_from_end);
}

static void wrch_autoadvance(CoreJobWS& job)
{
    const Point<OS::Unit>& advance(job.vdu5().autoAdvance());
    job.oldpoint.offset(advance);
}

static void wrch_updatecursor(CoreJobWS& job, Point<OS::Unit> advance)
{
    job.oldpoint.offset(advance);
}

static void wrch_tabcursor_common(CoreJobWS *core_job_ws,
                                  uint8_t tabx,
                                  uint8_t taby) {
    int32_t base_x = wrch_horizontalcharorg(core_job_ws,
                                            core_job_ws->cursorcontrol);
    int32_t base_y = wrch_verticalcharorg(core_job_ws,
                                          core_job_ws->cursorcontrol);
    const Point<OS::Unit>& charAdvance(core_job_ws->vdu5().charAdvance());
    const Point<OS::Unit>& lineAdvance(core_job_ws->vdu5().lineAdvance());

    int32_t x = base_x +
        charAdvance.x.raw() * (int32_t)tabx +
        lineAdvance.x.raw() * (int32_t)taby;
    int32_t y = base_y +
        charAdvance.y.raw() * (int32_t)tabx +
        lineAdvance.y.raw() * (int32_t)taby;
    core_job_ws->oldpoint.x.value = x;
    core_job_ws->oldpoint.y.value = y;
}

static int32_t wrch_horizontalcharorg(const CoreJobWS *core_job_ws,
                                      uint8_t cursorcontrol) {
    return core_job_ws->vdu5().horizontalCharOrigin(core_job_ws->graphicswindow,
                                                    cursorcontrol);
}

static int32_t wrch_verticalcharorg(const CoreJobWS *core_job_ws,
                                    uint8_t cursorcontrol) {
    return core_job_ws->vdu5().verticalCharOrigin(core_job_ws->graphicswindow,
                                                  core_job_ws->screenVars,
                                                  cursorcontrol);
}

VectorReturn InterceptWrch::passDownChar(uint8_t ch)
{
    // Pass directly to the remaining WrchV chain with passthrough set so our
    // interceptor declines the recursive call.
    m_ws.m_interceptor.addPassthrough(Passthrough_Wrch);

    m_regs[0] = ch;

    return VectorReturn::pass();
}

VectorReturn InterceptWrch::passDownString(const uint8_t *str, uint32_t length)
{
    for (uint32_t i = 0; i < length; ++i) {
        VectorReturn ret = passDownChar(str[i]);
        if (ret.isError())
            return ret;
    }

    return VectorReturn::pass();
}

MyError InterceptWrch::noPrinterControl()
{
    return m_ws.messages.lookupSingle(ErrorBlock_PrintCantPrinterVDU);
}

MyError InterceptWrch::noVDU4Chars()
{
    return m_ws.messages.lookupSingle(ErrorBlock_PrintCantVDU4);
}

static void wrch_enable(CoreJobWS *core_job_ws)
{
    core_job_ws->disabled = Disabled(core_job_ws->disabled & ~Disabled_VDU);
}

static void wrch_disable(CoreJobWS *core_job_ws)
{
    core_job_ws->disabled = Disabled(core_job_ws->disabled | Disabled_VDU);
}

static void wrch_backspace(CoreJobWS *core_job_ws)
{
    const Point<OS::Unit>& advance(core_job_ws->vdu5().charAdvance());
    wrch_updatecursor(*core_job_ws, -advance);
}

static void wrch_forwardspace(CoreJobWS *core_job_ws)
{
    const Point<OS::Unit>& advance(core_job_ws->vdu5().charAdvance());
    wrch_updatecursor(*core_job_ws, advance);
}

static void wrch_linefeed(CoreJobWS *core_job_ws)
{
    const Point<OS::Unit>& advance(core_job_ws->vdu5().lineAdvance());
    wrch_updatecursor(*core_job_ws, advance);
}

static void wrch_lineback(CoreJobWS *core_job_ws)
{
    const Point<OS::Unit>& advance(core_job_ws->vdu5().lineAdvance());
    wrch_updatecursor(*core_job_ws, -advance);
}

MyError InterceptWrch::clearBox()
{
    uint32_t rgb = 0;
    if (!gcol_lookupbg(0u, &rgb, m_job))
        return nullptr;

    MyError err = colour_setrealrgb(rgb, m_ws);
    if (err)
        return err;

    return plot_fillclipbox(m_ws);
}

static void wrch_carriagereturn(CoreJobWS *core_job_ws)
{
    uint8_t cursorcontrol = core_job_ws->cursorcontrol;
    if ((cursorcontrol & 0x08u) != 0u) {
        core_job_ws->oldpoint.y.value = wrch_verticalcharorg(core_job_ws,
                                                             cursorcontrol);
    } else {
        core_job_ws->oldpoint.x.value = wrch_horizontalcharorg(core_job_ws,
                                                               cursorcontrol);
    }
}

static void wrch_setgcol(CoreJobWS *job, uint8_t colour, uint8_t action)
{
    job->screenVars.setGCOLandColour(OS::GCOLAction(action), colour);
}

MyError InterceptWrch::noModeChanges()
{
    return m_ws.messages.lookupSingle(ErrorBlock_PrintCantModeChange);
}

MyError InterceptWrch::cannotHandleVDU23()
{
    return m_ws.messages.lookupSingle(ErrorBlock_PrintCantThisVDU23);
}

MyError InterceptWrch::deleteChar()
{
    uint32_t rgb = 0;
    if (!gcol_lookupbg(0u, &rgb, m_job))
        return nullptr;

    MyError err = colour_setrealrgb(rgb, m_ws);
    if (err)
        return err;

    const Point<OS::Unit>& advance(m_job.vdu5().autoAdvance());

    m_job.oldpoint -= advance;
    Point<OS::Unit> p(m_job.oldpoint);

    int32_t pixel = 1;
    pixel <<= m_job.screenVars.curryeig;
    p.y += pixel;

    p += m_job.origin;
    p -= m_job.usersoffset;

    return vdu5_delete(p.x.raw(), p.y.raw(), m_ws);
}

VectorReturn InterceptWrch::passControlSeq(uint8_t initial)
{
    VectorReturn ret = passDownChar(initial);
    if (ret.isError())
        return ret;

    static const uint8_t wrch_lengths[] = {
        0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 1, 2, 5, 0, 0, 1, 9, 8, 5, 0, 0, 4, 4, 0, 2
    };

    if (initial < ARRAY_SIZE(wrch_lengths)) {
        uint8_t length = wrch_lengths[initial];
        if (length != 0u) {
            const uint8_t *queue_end = wrch_queue_end(m_job);
            const uint8_t *start = queue_end - length;
            ret = passDownString(start, length);
        }
    }

    return ret;
}

MyError InterceptWrch::setDotPattern()
{
    const uint8_t *queue_end = wrch_queue_end(m_job);
    memcpy(m_job.dottedpattern, queue_end - 8,
           sizeof(m_job.dottedpattern));
    return nullptr;
}

MyError InterceptWrch::setCursorControl()
{
    MyError err = vdu5_flush(m_ws);
    if (err)
        return err;

    uint8_t *queue_end = wrch_queue_end(m_job);
    uint8_t cursorcontrol = m_job.cursorcontrol;
    cursorcontrol &= queue_end[-7];
    cursorcontrol ^= queue_end[-8];
    cursorcontrol |= 0x40u;
    m_job.cursorcontrol = cursorcontrol;

    adjustvdu5advances(&m_job);
    return nullptr;
}

MyError InterceptWrch::setFGTint()
{
    uint8_t *queue_end = wrch_queue_end(m_job);
    ((uint8_t *)&m_job.screenVars.fggcol)[0] = queue_end[-7];
    return nullptr;
}

MyError InterceptWrch::setBGTint()
{
    uint8_t *queue_end = wrch_queue_end(m_job);
    ((uint8_t *)&m_job.screenVars.bggcol)[0] = queue_end[-7];
    return nullptr;
}

MyError InterceptWrch::changeCharSize()
{
    MyError err = vdu5_flush(m_ws);
    if (err)
        return err;

    uint32_t word0 = wrch_queue_word(m_job, 8);
    uint32_t word1 = wrch_queue_word(m_job, 4);

    uint32_t x = word0 >> 16;
    uint32_t y = word1 & 0xFFFFu;

    uint32_t xeig = m_job.screenVars.currxeig;
    uint32_t yeig = m_job.screenVars.curryeig;
    x <<= xeig;
    y <<= yeig;

    uint8_t *queue_end = wrch_queue_end(m_job);
    uint8_t flags = queue_end[-7];

    if ((flags & 0x02u) != 0u) {
        m_job.vdu5().charSize().x = (int32_t)x;
        m_job.vdu5().charSize().y = (int32_t)y;
    }
    if ((flags & 0x04u) != 0u) {
        m_job.vdu5().charSpacing().x = (int32_t)x;
        m_job.vdu5().charSpacing().y = (int32_t)y;
    }

    adjustvdu5advances(&m_job);
    return nullptr;
}

VectorReturn InterceptWrch::vdu23_17()
{
    uint8_t* queue_end = wrch_queue_end(m_job);
    uint8_t reason = queue_end[-8];

    switch (reason) {
    case 0:
    case 1:
    case 5:
        return VectorReturn::pass();
    case 2:
        return setFGTint();
    case 3:
        return setBGTint();
    case 4:
        return passControlSeq(23);
    case 6:
        return passControlSeq(23);
    case 7:
        return changeCharSize();
    default:
        return cannotHandleVDU23();
    }
}

#if DoFontSpriteVdu
/* Font/sprite VDU 23 handlers are not yet fully ported. */
#endif

VectorReturn InterceptWrch::vdu23()
{
    uint8_t *queue_end = wrch_queue_end(m_job);
    uint8_t reason = queue_end[-9];

    if (reason >= 32u) {
        broadcast_vdu5_changed(m_ws, reason);
        return passControlSeq(23);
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
        return passControlSeq(23);
    case 6:
        return setDotPattern();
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
        return cannotHandleVDU23();
    case 16:
        return setCursorControl();
    case 17:
        return vdu23_17();
#if DoFontSpriteVdu
    case 25:
    case 26:
    case 27:
        /* TODO: font/sprite VDU 23 handlers. */
        return cannotHandleVDU23();
#else
    case 25:
    case 26:
    case 27:
        return m_ws.messages.lookupSingle(ErrorBlock_PrintCantFontSpriteVDU);
#endif
    default:
        return cannotHandleVDU23();
    }
}

MyError InterceptWrch::setClipBox()
{
    uint32_t lower = wrch_queue_word(m_job, 8);
    int32_t left = (int16_t)(lower & 0xFFFFu);
    int32_t bottom = (int16_t)(lower >> 16);

    uint32_t upper = wrch_queue_word(m_job, 4);
    int32_t right = (int16_t)(upper & 0xFFFFu);
    int32_t top = (int16_t)(upper >> 16);

    left += m_job.origin.x.raw();
    bottom += m_job.origin.y.raw();
    right += m_job.origin.x.raw();
    top += m_job.origin.y.raw();

    right += 1;
    top += 1;

    m_job.graphicswindow.set(left, bottom, right, top);

    left -= m_job.usersoffset.x.raw();
    bottom -= m_job.usersoffset.y.raw();
    right -= m_job.usersoffset.x.raw();
    top -= m_job.usersoffset.y.raw();

    return pagebox_setnewbox(left, bottom, right, top, m_ws);
}

#if DoFontSpriteVdu
static MyError wrch_plot_fontcall_dispatch(int32_t x2, int32_t y2,
                                                   int32_t x1, int32_t y1,
                                                   int32_t x0, int32_t y0,
                                                   CoreWS& ws)
{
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

static MyError wrch_plot_spritecall_dispatch(int32_t x2, int32_t y2,
                                                     int32_t x1, int32_t y1,
                                                     int32_t x0, int32_t y0,
                                                     CoreWS& ws)
{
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
        return ws.messages.lookupSingle(ErrorBlock_PrintNoCurrentSprite);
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

static MyError wrch_plot_dispatch_error(CoreWS& ws,
                                                const OS::ErrorView& err_block) {
    return ws.messages.lookupSingle(err_block);
}

#define ERRVIEW_PTR(e) ((const OS::ErrorView *)&(e))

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

MyError InterceptWrch::plot()
{
    uint8_t *queue_end = wrch_queue_end(m_job);
    uint8_t plot_type = queue_end[-5];
    uint32_t rgb = 0;
    int want_background = 0;
    MyError err = nullptr;

    if (plot_type == 0xB8u || plot_type == 0xBCu) {
        plot_type &= (uint8_t)~0xF8u;
    }

    uint32_t group = (uint32_t)plot_type >> 3;
    if (group >= ARRAY_SIZE(wrch_plot_dispatch))
        return wrch_plot_dispatch_error(m_ws, ErrorBlock_PrintCantUndefPlot);

    PlotDispatch dispatch = wrch_plot_dispatch[group];
    if (dispatch.err != nullptr)
        return wrch_plot_dispatch_error(m_ws, *dispatch.err);

    uint32_t word = wrch_queue_word(m_job, 4);

    Point<OS::Unit> p2 = Point<OS::Unit>(int16_t(word & 0xFFFFu), int16_t(word >> 16));

    if ((plot_type & 0x04u) == 0u) {
        p2 += m_job.oldpoint;
    } else {
        p2 += m_job.origin;
    }

    m_job.thispoint = p2;

    Point<OS::Unit> p1 = m_job.oldpoint;
    Point<OS::Unit> p0 = m_job.olderpoint;

    p2 -= m_job.usersoffset;
    p1 -= m_job.usersoffset;
    p0 -= m_job.usersoffset;

    uint32_t colour_type = plot_type & 0x03u;
    if (colour_type == 0u|| colour_type == 2)
        goto normal_return;

    want_background = (colour_type == 3);
    if (!gcol_lookupfgorbg(want_background, 0, &rgb, m_job))
        goto normal_return;

    err = colour_setrealrgb(rgb, m_ws);
    if (err)
        return err;

    err = dispatch.fn(p2.x.raw(), p2.y.raw(), 
                      p1.x.raw(), p1.y.raw(),
                      p0.x.raw(), p0.y.raw(), m_ws);
    if (err)
        return err;

normal_return:
#if DoFontSpriteVdu
    if (m_job.doingfontplot == 0u)
#endif
    {
        m_job.oldestpoint = m_job.olderpoint;
        m_job.olderpoint = m_job.oldpoint;
        m_job.oldpoint = m_job.thispoint;
    }

    return nullptr;
}

VectorReturn InterceptWrch::controlSequence(uint8_t initial)
{
    CoreJobWS& job = m_job;

    MyError err = vdu5_flush(m_ws);
    if (err)
        return err;

    if ((job.disabled & Disabled_VDU) != 0u && initial != 6u)
        return VectorReturn::pass();

    switch (initial) {
    case 0:
        return VectorReturn::pass();
    case 1:
    case 2:
        return noPrinterControl();
    case 3:
        return VectorReturn::pass();
    case 4:
        return noVDU4Chars();
    case 5:
        return VectorReturn::pass();
    case 6:
        wrch_enable(&job);
        return VectorReturn::pass();
    case 7:
        return passControlSeq(initial);
    case 8:
        wrch_backspace(&job);
        return VectorReturn::pass();
    case 9:
        wrch_forwardspace(&job);
        return VectorReturn::pass();
    case 10:
        wrch_linefeed(&job);
        return VectorReturn::pass();
    case 11:
        wrch_lineback(&job);
        return VectorReturn::pass();
    case 12:
        return clearBox();
    case 13:
        wrch_carriagereturn(&job);
        return VectorReturn::pass();
    case 14:
    case 15:
        return VectorReturn::pass();
    case 16:
        return clearBox();
    case 17:
        return VectorReturn::pass();
    case 18: {
        uint8_t *queue_end = wrch_queue_end(job);
        wrch_setgcol(&job, queue_end[-1], queue_end[-2]);
        return VectorReturn::pass();
    }
    case 19:
    case 20:
        return passControlSeq(initial);
    case 21:
        wrch_disable(&m_job);
        return VectorReturn::pass();
    case 22:
        return noModeChanges();
    case 23:
        return vdu23();
    case 24:
        return setClipBox();
    case 25:
        return plot();
    case 26:
        return wrch_defaultbox(m_ws);
    case 27:
    case 28:
        return VectorReturn::pass();
    case 29: {
        uint32_t word = wrch_queue_word(job, 4);
        job.origin = Point<OS::Unit>(int16_t(word & 0xFFFFu), int16_t(word >> 16));
        return VectorReturn::pass();
    }
    case 30:
        wrch_tabcursor_common(&job, 0, 0);
        return VectorReturn::pass();
    case 31: {
        uint8_t *queue_end = wrch_queue_end(job);
        uint8_t tabx = queue_end[-2];
        uint8_t taby = queue_end[-1];
        wrch_tabcursor_common(&job, tabx, taby);
        return VectorReturn::pass();
    }
    case 32:
        return deleteChar();
    default:
        return VectorReturn::pass();
    }
}

MyError wrch_defaultbox(CoreWS& ws)
{
    CoreJobWS* job = ws.currentws;

    job->origin = Point<OS::Unit>();
    job->thispoint = Point<OS::Unit>();
    job->oldpoint = Point<OS::Unit>();
    job->olderpoint = Point<OS::Unit>();
    job->oldestpoint = Point<OS::Unit>();

    int32_t left = job->usersoffset.x.raw();
    int32_t bottom = job->usersoffset.y.raw();
    int32_t right = job->usersbox.x.raw() + left;
    int32_t top = job->usersbox.y.raw() + bottom;

    int32_t xshift = (int32_t)job->screenVars.currxeig;
    int32_t yshift = (int32_t)job->screenVars.curryeig;
    left = (left >> xshift) << xshift;
    bottom = (bottom >> yshift) << yshift;
    right = (right >> xshift) << xshift;
    top = (top >> yshift) << yshift;

    job->graphicswindow.set(left, bottom, right, top);

    return pagebox_setmaxbox(ws);
}

MyError wrch_selectsprite(CoreWS& ws,
                                  const void *sprite_area,
                                  const void *sprite_name) {
    (void)sprite_area;
    (void)sprite_name;
#if DoFontSpriteVdu
    (void)ws;
    /* TODO: still to be implemented. */
    return nullptr;
#else
    return ws.messages.lookupSingle(ErrorBlock_PrintCantFontSpriteVDU);
#endif
}

VectorReturn InterceptWrch::intercept(Regs& regs, CoreWS& ws)
{
    // Is this VDU output we're not interested in?
    if (ws.m_interceptor.hasPassthrough(Passthrough_Wrch))
        return VectorReturn::pass();

    // intercept but do precisely nothing if it is a counting pass
    if (ws.counting_pass)
        return VectorReturn::pass();

    // Pick up current job's workspace, check for persistent errors, enable
    // ESCAPEs and pass through recursive OS_WriteC's

    InterceptWrch self(ws, *ws.currentws, ws.currenthandle, regs);

    return self.intercept();
}

VectorReturn InterceptWrch::intercept()
{
    // Continuation of `interceptwrch`, but as a class member.
    VectorReturn ret = m_job.checkPersistentError();
    if (ret.isError())
        return ret;

    ret = m_ws.m_escapeState.enable();
    if (ret.isError())
        return finish(ret);

#if DoFontSpriteVdu
        LDRB    R2,doingfontplot
        CMP     R2,#0                           ;NB clears V
        BNE     interceptwrch_fontplot
#endif

    // Note 'ch' can apparently be > 0xff, which Acorn's printer
    // drivers do not handle.
    uint8_t c = (uint8_t)m_regs[0];

    // Are we queueing VDU characters?
    if (m_job.wrch().queueActive()) {
        // Yes. Add it to the queue, then deal with the complete sequence if it's
        // finished.
        uint8_t pos = m_job.wrch().appendQueued(c);

        if (pos == 0) {
            uint8_t initial = m_job.wrch().initialChar();
            ret = controlSequence(initial);
        }

        return finish(ret);
    }

    // No. Start by separating out control characters and DELETEs.

    if (c < 32u) {
        static const uint8_t wrch_lengths[] = {
            0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
            0, 1, 2, 5, 0, 0, 1, 9, 8, 5, 0, 0, 4, 4, 0, 2
        };
        uint8_t length = wrch_lengths[c];
        if (length != 0u) {
            m_job.wrch().beginSequence(c, length);
            return finish(VectorReturn::pass());
        }
        ret = controlSequence(c);
        return finish(ret);
    }

    if (c == 127) {
        ret = controlSequence(32);
        return finish(ret);
    }

    /* This is a text character. First set the correct colour. */
    uint32_t rgb = 0;
    if (!gcol_lookupfg(0, &rgb, m_job)) {
        wrch_autoadvance(m_job);
        return finish(VectorReturn::pass());
    }

    ret = colour_setrealrgb(rgb, m_ws);
    if (ret.isError())
        return finish(ret);

    // Then calculate the top left corner of the character - one screen pixel up
    // from the indicated position, and adjusted by graphics origin and user's
    // box origin.
    int32_t pixel = 1;
    pixel <<= m_job.screenVars.curryeig;

    Point<OS::Unit> pos = m_job.oldpoint;
    pos.y += pixel;
    pos += m_job.origin;
    pos -= m_job.usersoffset;

    ret = vdu5_char(c, pos.x.raw(), pos.y.raw(), m_ws);
    if (ret.isError())
        return finish(ret);

    wrch_autoadvance(m_job);

    return finish(VectorReturn::pass());
}
