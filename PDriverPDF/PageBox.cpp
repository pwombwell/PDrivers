#include "PDriverPDF/PageBox.h"

#include <stddef.h>

#include "PDriverPDF/Colour.h"
#include "PDriverPDF/PDriverPDF.h"
#include "PDriverPDF/Plot.h"
#include "PDriverPDF/Private.h"
#include "PDriverPDF/Vdu5.h"

/* Page control and box generation routines for the PDF printer driver. */

static _kernel_oserror *pdf_rect(int32_t x,
                                int32_t y,
                                int32_t w,
                                int32_t h,
                            PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_numberspace(x, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(y, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(w, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(h, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("re\n", ps_ws);
}

static _kernel_oserror *output_realspace(int32_t numerator,
                                        int32_t denominator,
                                    PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_real(numerator, denominator, ps_ws);
    if (err) {
        return err;
    }
    return output_character(' ', ps_ws);
}

static int32_t pagebox_mp_to_units(int32_t mp_value) {
    /* Convert millipoints to OS units (1 OS unit = 400 millipoints). */
    if (mp_value >= 0) {
        return (mp_value + 200) / 400;
    }
    return (mp_value - 200) / 400;
}

static _kernel_oserror *pagebox_clearclips(PDriverPDFJobWorkspace *ps_job_ws,
                                          PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = NULL;
    if (ps_job_ws->jobclipped != 0) {
        err = output_immstring("Q\n", ps_ws);
        if (err) {
            return err;
        }
        ps_job_ws->jobclipped = 0;
    }
    while (ps_job_ws->jobbaseclip != 0) {
        err = output_immstring("Q\n", ps_ws);
        if (err) {
            return err;
        }
        ps_job_ws->jobbaseclip -= 1;
    }
    return NULL;
}

/* Merge a rectangle-space point into the page bounding box.
 * The rectangle transform is applied, then the bottom-left offset added.
 * Intermediate units are in 1/(1000*2^12) points to preserve precision.
 */
static void pagebox_mergepointintopagebbox(int32_t x,
                                           int32_t y,
                                           const UserRectangle *rect,
                                           int32_t *left,
                                           int32_t *bottom,
                                           int32_t *right,
                                           int32_t *top) {
    int32_t ax_lo = 0, ax_hi = 0;
    int32_t bx_lo = 0, bx_hi = 0;
    int32_t cy_lo = 0, cy_hi = 0;
    int32_t dy_lo = 0, dy_hi = 0;

    arith_dpmult(rect->recttransform[0], x, &ax_lo, &ax_hi);
    arith_dpmult(rect->recttransform[1], x, &bx_lo, &bx_hi);
    arith_dpmult(rect->recttransform[2], y, &cy_lo, &cy_hi);
    arith_dpmult(rect->recttransform[3], y, &dy_lo, &dy_hi);

    int64_t axcy = ((int64_t)ax_hi << 32) | (uint32_t)ax_lo;
    axcy += ((int64_t)cy_hi << 32) | (uint32_t)cy_lo;

    int64_t bxdy = ((int64_t)bx_hi << 32) | (uint32_t)bx_lo;
    bxdy += ((int64_t)dy_hi << 32) | (uint32_t)dy_lo;

    int64_t scaled_x = axcy * 25;
    int64_t scaled_y = bxdy * 25;

    scaled_x += ((int64_t)rect->rectbottomleft[0] << 12);
    scaled_y += ((int64_t)rect->rectbottomleft[1] << 12);

    const uint32_t divisor = 1000u << 12;
    int32_t xq = 0;
    int32_t yq = 0;
    uint32_t xrem = 0;
    uint32_t yrem = 0;

    arith_dpdivmod((int32_t)scaled_x, (int32_t)(scaled_x >> 32),
                   divisor, &xq, &xrem);
    arith_dpdivmod((int32_t)scaled_y, (int32_t)(scaled_y >> 32),
                   divisor, &yq, &yrem);

    if (*left > xq) {
        *left = xq;
    }
    if (*bottom > yq) {
        *bottom = yq;
    }

    if (xrem != 0) {
        xq += 1;
    }
    if (yrem != 0) {
        yq += 1;
    }

    if (*right < xq) {
        *right = xq;
    }
    if (*top < yq) {
        *top = yq;
    }
}

_kernel_oserror *pagebox_setup(int32_t copies,
                              uint32_t page_sequence,
                              const char *page_number,
                              CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    (void)copies;
    (void)page_sequence;
    (void)page_number;

    core_ws->counting_pass = 0u;

#if PSDebugPageBox
    _kernel_oserror *err = output_immstring(handle, ps_ws, "% pagebox_setup\n");
    if (err) {
        return err;
    }
#endif

    ps_job_ws->currentrect = core_job_ws->rectlist.head();
    ps_job_ws->jobbaseclip = 0;
    ps_job_ws->jobclipped = 0;

    int32_t left = 0x7FFFFFFF;
    int32_t bottom = 0x7FFFFFFF;
    int32_t right = (int32_t)0x80000000u;
    int32_t top = (int32_t)0x80000000u;

    const UserRectangle *rect = core_job_ws->rectlist.head();
    while (rect != NULL) {
        pagebox_mergepointintopagebbox(0, 0, rect, &left, &bottom, &right, &top);
        pagebox_mergepointintopagebbox(rect->rectbox[0], 0, rect,
                                       &left, &bottom, &right, &top);
        pagebox_mergepointintopagebbox(rect->rectbox[0], rect->rectbox[1], rect,
                                       &left, &bottom, &right, &top);
        pagebox_mergepointintopagebbox(0, rect->rectbox[1], rect,
                                       &left, &bottom, &right, &top);
        rect = rect->nextrectangle;
    }

    if (ps_job_ws->jobboundingbox[0] > left) {
        ps_job_ws->jobboundingbox[0] = left;
    }
    if (ps_job_ws->jobboundingbox[1] > bottom) {
        ps_job_ws->jobboundingbox[1] = bottom;
    }
    if (ps_job_ws->jobboundingbox[2] < right) {
        ps_job_ws->jobboundingbox[2] = right;
    }
    if (ps_job_ws->jobboundingbox[3] < top) {
        ps_job_ws->jobboundingbox[3] = top;
    }

    return pdf_begin_page(0, 0,
                          (int32_t)core_job_ws->pageSize.width,
                          (int32_t)core_job_ws->pageSize.height,
                          ps_job_ws, ps_ws);
}

_kernel_oserror *pagebox_nextbox(int32_t copies_in,
                                int32_t *copies_out,
                                uint32_t *rect_id_out,
                                int32_t *left_out,
                                int32_t *bottom_out,
                                int32_t *right_out,
                                int32_t *top_out,
                                CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
#if PSDebugPageBox
    _kernel_oserror *err = output_immstring(handle, ps_ws, "% pagebox_nextbox\n");
    if (err) {
        return err;
    }
#endif

    UserRectangle *rect = ps_job_ws->currentrect;
    if (rect != NULL) {
        ps_job_ws->currentrect = rect->nextrectangle;
    }

    if (rect == NULL) {
        _kernel_oserror *err = pagebox_clearclips(ps_job_ws, ps_ws);
        if (err) {
            return err;
        }
        err = pdf_end_page(ps_job_ws, ps_ws);
        if (err) {
            return err;
        }
        if (copies_out) {
            *copies_out = 0;
        }
        return NULL;
    }

    vdu5_changed(core_ws, (uint32_t)-1);

    core_job_ws->usersbg = rect->rectanglebg;

    core_job_ws->usersbottomleft[0] = rect->rectbottomleft[0];
    core_job_ws->usersbottomleft[1] = rect->rectbottomleft[1];

    core_job_ws->userstransform[0] = rect->recttransform[0];
    core_job_ws->userstransform[1] = rect->recttransform[1];
    core_job_ws->userstransform[2] = rect->recttransform[2];
    core_job_ws->userstransform[3] = rect->recttransform[3];

    core_job_ws->usersoffset[0] = rect->rectoffset[0];
    core_job_ws->usersoffset[1] = rect->rectoffset[1];
    core_job_ws->usersbox[0] = rect->rectbox[0];
    core_job_ws->usersbox[1] = rect->rectbox[1];

    _kernel_oserror *err = pagebox_setmaxbox(core_ws);
    if (err) {
        return err;
    }

    if (copies_out) {
        *copies_out = copies_in;
    }
    if (rect_id_out) {
        *rect_id_out = rect->rectangleid;
    }
    if (left_out) {
        *left_out = 0;
    }
    if (bottom_out) {
        *bottom_out = 0;
    }
    if (right_out) {
        *right_out = rect->rectbox[0];
    }
    if (top_out) {
        *top_out = rect->rectbox[1];
    }

    return NULL;
}

_kernel_oserror *pagebox_setmaxbox(CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
#if PSDebugPageBox
    _kernel_oserror *err = output_immstring("% pagebox_setmaxbox\n", ps_ws);
    if (err) {
        return err;
    }
#endif

    _kernel_oserror *err = pagebox_clearclips(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }

    err = output_immstring("q\n", ps_ws);
    if (err) {
        return err;
    }

    int32_t left = pagebox_mp_to_units((int32_t)core_job_ws->pageSize.leftX);
    int32_t bottom = pagebox_mp_to_units((int32_t)core_job_ws->pageSize.bottomY);
    int32_t width = pagebox_mp_to_units((int32_t)(core_job_ws->pageSize.rightX - core_job_ws->pageSize.leftX));
    int32_t height = pagebox_mp_to_units((int32_t)(core_job_ws->pageSize.topY - core_job_ws->pageSize.bottomY));

    err = pdf_rect(left, bottom, width, height, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("W\nn\n", ps_ws);
    if (err) {
        return err;
    }

    err = output_immstring("q\n", ps_ws);
    if (err) {
        return err;
    }

    err = output_realspace(core_job_ws->userstransform[0], 65536, ps_ws);
    if (err) {
        return err;
    }
    err = output_realspace(core_job_ws->userstransform[1], 65536, ps_ws);
    if (err) {
        return err;
    }
    err = output_realspace(core_job_ws->userstransform[2], 65536, ps_ws);
    if (err) {
        return err;
    }
    err = output_realspace(core_job_ws->userstransform[3], 65536, ps_ws);
    if (err) {
        return err;
    }

    int32_t trans_x = pagebox_mp_to_units(core_job_ws->usersbottomleft[0]);
    int32_t trans_y = pagebox_mp_to_units(core_job_ws->usersbottomleft[1]);
    err = output_numberspace(trans_x, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(trans_y, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("cm\n", ps_ws);
    if (err) {
        return err;
    }

    int32_t box_w = core_job_ws->usersbox[0];
    int32_t box_h = core_job_ws->usersbox[1];
    err = pdf_rect(0, 0, box_w, box_h, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("W\nn\n", ps_ws);
    if (err) {
        return err;
    }

    ps_job_ws->jobbaseclip = 2;
    return NULL;
}

_kernel_oserror *pagebox_cleartobg(CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
#if PSDebugPageBox
    _kernel_oserror *err = output_immstring("% pagebox_cleartobg\n", ps_ws);
    if (err) {
        return err;
    }
#endif

    _kernel_oserror *err = colour_setrealrgb(core_job_ws->usersbg, core_ws);
    if (err) {
        return err;
    }
    return plot_fillclipbox(core_ws);
}

_kernel_oserror *pagebox_setnewbox(int32_t left,
                                  int32_t bottom,
                                  int32_t right,
                                  int32_t top,
                                  CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
#if PSDebugPageBox
    _kernel_oserror *err = output_immstring("% pagebox_setnewbox\n", ps_ws);
    if (err) {
        return err;
    }
#endif

    _kernel_oserror *err = pagebox_setmaxbox(core_ws);
    if (err) {
        return err;
    }
    err = output_immstring("q\n", ps_ws);
    if (err) {
        return err;
    }
    ps_job_ws->jobclipped = 1;

    int32_t width = right - left;
    int32_t height = top - bottom;
    err = pdf_rect(left, bottom, width, height, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("W\nn\n", ps_ws);
}

/* PDF backend does not emit PS prologues. */
