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

static MyError pdf_rect(OS::Unit x,
                        OS::Unit y,
                        OS::Unit w,
                        OS::Unit h,
                        PDriverWS& psWS)
{
    MyError err;
    if ((err = output_numberspace(x.raw(), psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(y.raw(), psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(w.raw(), psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(h.raw(), psWS)) != nullptr)
        return err;

    return output_immstring("re\n", psWS);
}

static MyError output_realspace(Base::Fixed<16> v, PDriverWS& psWS)
{
    MyError err = output_real(v.raw(), 65536, psWS);
    if (err) {
        return err;
    }
    return output_character(' ', psWS);
}

static MyError pagebox_clearclips(JobWS& jobWS,
                                          PDriverWS& psWS)
{
    MyError err = nullptr;
    if (jobWS.jobclipped) {
        err = output_immstring("Q\n", psWS);
        if (err) {
            return err;
        }
        jobWS.jobclipped = false;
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

MyError pagebox_setup(int32_t copies,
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
    MyError err = output_immstring("% pagebox_setup\n", psWS);
    if (err) {
        return err;
    }
#endif

    ps_job_ws->currentrect = core_job_ws->rectlist.head();
    ps_job_ws->jobbaseclip = 0;
    ps_job_ws->jobclipped = false;

    return pdf_begin_page(0, 0,
                          core_job_ws->pageSize.width.raw(),
                          core_job_ws->pageSize.height.raw(),
                          *ps_job_ws, psWS);
}

MyError pagebox_nextbox(int32_t copies_in,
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
    MyError err = output_immstring("% pagebox_nextbox\n", psWS);
    if (err) {
        return err;
    }
#endif

    UserRectangle *rect = ps_job_ws->currentrect;
    if (rect != nullptr) {
        ps_job_ws->currentrect = rect->next();
    }

    if (rect == nullptr) {
        MyError err = pagebox_clearclips(*ps_job_ws, psWS);
        if (err) {
            return err;
        }
        err = pdf_end_page(*ps_job_ws, psWS);
        if (err) {
            return err;
        }

        *copies_out = 0;

        return nullptr;
    }

    vdu5_changed(ws, (uint32_t)-1);

    core_job_ws->usersbg = rect->rectanglebg;

    core_job_ws->usersbottomleft = rect->rectbottomleft;
    core_job_ws->userstransform[0] = rect->recttransform[0];
    core_job_ws->userstransform[1] = rect->recttransform[1];
    core_job_ws->userstransform[2] = rect->recttransform[2];
    core_job_ws->userstransform[3] = rect->recttransform[3];
    core_job_ws->usersoffset = rect->rectoffset;
    core_job_ws->usersbox = rect->rectbox;

    MyError err = pagebox_setmaxbox(ws);
    if (err) {
        return err;
    }

    *copies_out = copies_in;
    *rect_id_out = rect->rectangleid;
    *left_out = 0;
    *bottom_out = 0;
    *right_out = rect->rectbox.x.raw();
    *top_out = rect->rectbox.y.raw();

    return nullptr;
}

MyError pagebox_setmaxbox(CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSDebugPageBox
    MyError err = output_immstring("% pagebox_setmaxbox\n", psWS);
    if (err) {
        return err;
    }
#endif

    MyError err = pagebox_clearclips(*ps_job_ws, psWS);
    if (err) {
        return err;
    }

    err = output_immstring("q\n", psWS);
    if (err) {
        return err;
    }

    OS::Millipoint left = core_job_ws->pageSize.leftX;
    OS::Millipoint bottom = core_job_ws->pageSize.bottomY;
    OS::Millipoint width = core_job_ws->pageSize.rightX - core_job_ws->pageSize.leftX;
    OS::Millipoint height = core_job_ws->pageSize.topY - core_job_ws->pageSize.bottomY;

    if ((err = pdf_rect(left.toOSUnit(), bottom.toOSUnit(), width.toOSUnit(), height.toOSUnit(), psWS)) != nullptr)
        return err;
    if ((err = output_immstring("W\nn\n", psWS)) != nullptr)
        return err;

    if ((err = output_immstring("q\n", psWS)) != nullptr)
        return err;

    if ((err = output_realspace(core_job_ws->userstransform[0], psWS)) != nullptr)
        return err;
    if ((err = output_realspace(core_job_ws->userstransform[1], psWS)) != nullptr)
        return err;
    if ((err = output_realspace(core_job_ws->userstransform[2], psWS)) != nullptr)
        return err;
    if ((err = output_realspace(core_job_ws->userstransform[3], psWS)) != nullptr)
        return err;

    Point<OS::Millipoint>& trans(core_job_ws->usersbottomleft);
    if ((err = output_numberspace(trans.x.toOSUnit().raw(), psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(trans.y.toOSUnit().raw(), psWS)) != nullptr)
        return err;
    if ((err = output_immstring("cm\n", psWS)) != nullptr)
        return err;

    Point<OS::Unit> boxSize = core_job_ws->usersbox;
    if ((err = pdf_rect(0, 0, boxSize.x, boxSize.y, psWS)) != nullptr)
        return err;
    if ((err = output_immstring("W\nn\n", psWS)) != nullptr)
        return err;

    ps_job_ws->jobbaseclip = 2;
    return nullptr;
}

MyError pagebox_cleartobg(CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSDebugPageBox
    MyError err = output_immstring("% pagebox_cleartobg\n", psWS);
    if (err) {
        return err;
    }
#endif

    MyError err = colour_setrealrgb(core_job_ws->usersbg, ws);
    if (err) {
        return err;
    }
    return plot_fillclipbox(ws);
}

MyError pagebox_setnewbox(int32_t left,
                                  int32_t bottom,
                                  int32_t right,
                                  int32_t top,
                                  CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSDebugPageBox
    MyError err = output_immstring("% pagebox_setnewbox\n", psWS);
    if (err) {
        return err;
    }
#endif

    MyError err;
    
    if ((err = pagebox_setmaxbox(ws)) != nullptr)
        return err;
    if ((err = output_immstring("q\n", psWS)) != nullptr)
        return err;
    ps_job_ws->jobclipped = true;

    int32_t width = right - left;
    int32_t height = top - bottom;
    if ((err = pdf_rect(left, bottom, width, height, psWS)) != nullptr)
        return err;
    return output_immstring("W\nn\n", psWS);
}

/* PDF backend does not emit PS prologues. */
