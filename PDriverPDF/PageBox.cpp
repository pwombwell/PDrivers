#include "Core/PDriver.h"
#include "PageBox.h"

#include "Colour.h"
#include "PDriverPDF.h"
#include "Plot.h"
#include "Private.h"
#include "Vdu5.h"

#include "Core/Job.h"
#include "Core/Workspace.h"

#include <stddef.h>

/* Page control and box generation routines for the PDF printer driver. */

static _kernel_oserror *pdf_rect(int32_t x,
                                int32_t y,
                                int32_t w,
                                int32_t h,
                            PDriverWS& psWS)
{
    _kernel_oserror *err = output_numberspace(x, psWS);
    if (err) {
        return err;
    }
    err = output_numberspace(y, psWS);
    if (err) {
        return err;
    }
    err = output_numberspace(w, psWS);
    if (err) {
        return err;
    }
    err = output_numberspace(h, psWS);
    if (err) {
        return err;
    }
    return output_immstring("re\n", psWS);
}

static _kernel_oserror *output_realspace(int32_t numerator,
                                        int32_t denominator,
                                    PDriverWS& psWS)
{
    _kernel_oserror *err = output_real(numerator, denominator, psWS);
    if (err) {
        return err;
    }
    return output_character(' ', psWS);
}

static int32_t pagebox_mp_to_units(int32_t mp_value) {
    /* Convert millipoints to OS units (1 OS unit = 400 millipoints). */
    if (mp_value >= 0) {
        return (mp_value + 200) / 400;
    }
    return (mp_value - 200) / 400;
}

static _kernel_oserror *pagebox_clearclips(JobWS& jobWS,
                                          PDriverWS& psWS)
{
    _kernel_oserror *err = nullptr;
    if (jobWS.jobclipped != 0) {
        err = output_immstring("Q\n", psWS);
        if (err) {
            return err;
        }
        jobWS.jobclipped = 0;
    }
    while (jobWS.jobbaseclip != 0) {
        err = output_immstring("Q\n", psWS);
        if (err) {
            return err;
        }
        jobWS.jobbaseclip -= 1;
    }
    return nullptr;
}

_kernel_oserror *pagebox_setup(int32_t copies,
                              uint32_t page_sequence,
                              const char *page_number,
                              CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    (void)copies;
    (void)page_sequence;
    (void)page_number;

    ws.counting_pass = 0u;

#if PSDebugPageBox
    _kernel_oserror *err = output_immstring("% pagebox_setup\n", psWS);
    if (err) {
        return err;
    }
#endif

    ps_job_ws->currentrect = core_job_ws->rectlist.head();
    ps_job_ws->jobbaseclip = 0;
    ps_job_ws->jobclipped = 0;

    return pdf_begin_page(0, 0,
                          (int32_t)core_job_ws->pageSize.width,
                          (int32_t)core_job_ws->pageSize.height,
                          *ps_job_ws, psWS);
}

_kernel_oserror *pagebox_nextbox(int32_t copies_in,
                                int32_t *copies_out,
                                uint32_t *rect_id_out,
                                int32_t *left_out,
                                int32_t *bottom_out,
                                int32_t *right_out,
                                int32_t *top_out,
                                CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSDebugPageBox
    _kernel_oserror *err = output_immstring("% pagebox_nextbox\n", psWS);
    if (err) {
        return err;
    }
#endif

    UserRectangle *rect = ps_job_ws->currentrect;
    if (rect != nullptr) {
        ps_job_ws->currentrect = rect->next();
    }

    if (rect == nullptr) {
        _kernel_oserror *err = pagebox_clearclips(*ps_job_ws, psWS);
        if (err) {
            return err;
        }
        err = pdf_end_page(*ps_job_ws, psWS);
        if (err) {
            return err;
        }
        if (copies_out) {
            *copies_out = 0;
        }
        return nullptr;
    }

    vdu5_changed(ws, (uint32_t)-1);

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

    _kernel_oserror *err = pagebox_setmaxbox(ws);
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

    return nullptr;
}

_kernel_oserror *pagebox_setmaxbox(CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSDebugPageBox
    _kernel_oserror *err = output_immstring("% pagebox_setmaxbox\n", psWS);
    if (err) {
        return err;
    }
#endif

    _kernel_oserror *err = pagebox_clearclips(*ps_job_ws, psWS);
    if (err) {
        return err;
    }

    err = output_immstring("q\n", psWS);
    if (err) {
        return err;
    }

    int32_t left = pagebox_mp_to_units((int32_t)core_job_ws->pageSize.leftX);
    int32_t bottom = pagebox_mp_to_units((int32_t)core_job_ws->pageSize.bottomY);
    int32_t width = pagebox_mp_to_units((int32_t)(core_job_ws->pageSize.rightX - core_job_ws->pageSize.leftX));
    int32_t height = pagebox_mp_to_units((int32_t)(core_job_ws->pageSize.topY - core_job_ws->pageSize.bottomY));

    err = pdf_rect(left, bottom, width, height, psWS);
    if (err) {
        return err;
    }
    err = output_immstring("W\nn\n", psWS);
    if (err) {
        return err;
    }

    err = output_immstring("q\n", psWS);
    if (err) {
        return err;
    }

    err = output_realspace(core_job_ws->userstransform[0], 65536, psWS);
    if (err) {
        return err;
    }
    err = output_realspace(core_job_ws->userstransform[1], 65536, psWS);
    if (err) {
        return err;
    }
    err = output_realspace(core_job_ws->userstransform[2], 65536, psWS);
    if (err) {
        return err;
    }
    err = output_realspace(core_job_ws->userstransform[3], 65536, psWS);
    if (err) {
        return err;
    }

    int32_t trans_x = pagebox_mp_to_units(core_job_ws->usersbottomleft[0]);
    int32_t trans_y = pagebox_mp_to_units(core_job_ws->usersbottomleft[1]);
    err = output_numberspace(trans_x, psWS);
    if (err) {
        return err;
    }
    err = output_numberspace(trans_y, psWS);
    if (err) {
        return err;
    }
    err = output_immstring("cm\n", psWS);
    if (err) {
        return err;
    }

    int32_t box_w = core_job_ws->usersbox[0];
    int32_t box_h = core_job_ws->usersbox[1];
    err = pdf_rect(0, 0, box_w, box_h, psWS);
    if (err) {
        return err;
    }
    err = output_immstring("W\nn\n", psWS);
    if (err) {
        return err;
    }

    ps_job_ws->jobbaseclip = 2;
    return nullptr;
}

_kernel_oserror *pagebox_cleartobg(CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSDebugPageBox
    _kernel_oserror *err = output_immstring("% pagebox_cleartobg\n", psWS);
    if (err) {
        return err;
    }
#endif

    _kernel_oserror *err = colour_setrealrgb(core_job_ws->usersbg, ws);
    if (err) {
        return err;
    }
    return plot_fillclipbox(ws);
}

_kernel_oserror *pagebox_setnewbox(int32_t left,
                                  int32_t bottom,
                                  int32_t right,
                                  int32_t top,
                                  CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSDebugPageBox
    _kernel_oserror *err = output_immstring("% pagebox_setnewbox\n", psWS);
    if (err) {
        return err;
    }
#endif

    _kernel_oserror *err = pagebox_setmaxbox(ws);
    if (err) {
        return err;
    }
    err = output_immstring("q\n", psWS);
    if (err) {
        return err;
    }
    ps_job_ws->jobclipped = 1;

    int32_t width = right - left;
    int32_t height = top - bottom;
    err = pdf_rect(left, bottom, width, height, psWS);
    if (err) {
        return err;
    }
    return output_immstring("W\nn\n", psWS);
}

/* PDF backend does not emit PS prologues. */
