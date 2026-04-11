#include "Core/PDriver.h"

#include "Colour.h"
#include "PDriverPDF.h"
#include "Plot.h"
#include "Private.h"
#include "VDU5.h"

#include "Core/Device.h"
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

MyError pagebox_nextbox(uint32_t& copies,
                        uint32_t& rectId,
                        Geometry::Rect<OS::Unit>& box,
                        CoreWS& ws)
{
    MyError err;
    JobWS& job = (JobWS&)*ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSDebugPageBox
    if ((err = output_immstring("% pagebox_nextbox\n", psWS)) != nullptr)
        return err;
#endif

    UserRectangle *rect = job.currentrect;
    if (rect != nullptr)
        job.currentrect = rect->next();

    if (rect == nullptr) {
        if ((err = pagebox_clearclips(job, psWS)) != nullptr)
            return err;
        if ((err = pdf_end_page(job, psWS)) != nullptr)
            return err;

        copies = 0;

        return nullptr;
    }

    vdu5_changed(ws, (uint32_t)-1);

    job.usersbg = rect->rectanglebg;

    job.usersbottomleft = rect->rectbottomleft;

    job.userstransform[0] = rect->recttransform[0];
    job.userstransform[1] = rect->recttransform[1];
    job.userstransform[2] = rect->recttransform[2];
    job.userstransform[3] = rect->recttransform[3];
    job.usersoffset = rect->rectoffset;
    job.usersbox = rect->rectbox;

    if ((err = pagebox_setmaxbox(ws)) != nullptr)
        return err;

    rectId = rect->rectangleid;
    box = Geometry::Rect<OS::Unit>(Offset<OS::Unit>(0,0), rect->rectbox);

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

    Size<OS::Unit> boxSize = core_job_ws->usersbox;
    if ((err = pdf_rect(0, 0, boxSize.width, boxSize.height, psWS)) != nullptr)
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

MyError pagebox_setnewbox(const Rect<OS::Unit>& box, CoreWS& ws)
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

    if ((err = pdf_rect(box.x0, box.y0, box.width(), box.height(), psWS)) != nullptr)
        return err;
    return output_immstring("W\nn\n", psWS);
}

/* PDF backend does not emit PS prologues. */
