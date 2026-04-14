#include "Core/PDriver.h"

#include "Colour.h"
#include "Output.h"
#include "PDriverPDF.h"
#include "Plot.h"
#include "Private.h"

#include "Core/Device.h"
#include "Core/Job.h"
#include "Core/Workspace.h"

#include <stddef.h>

/* Page control and box generation routines for the PDF printer driver. */

static MyError output_realspace(Base::Fixed<16> v, Output& output)
{
    MyError err = output.writeReal(v.raw(), 65536);
    if (err) {
        return err;
    }
    return output.write(' ');
}

static MyError pagebox_clearclips(JobWS& jobWS)
{
    MyError err = nullptr;
    Output output(jobWS);

    if (jobWS.jobclipped) {
        err = output.write("Q\n");
        if (err) {
            return err;
        }
        jobWS.jobclipped = false;
    }
    while (jobWS.jobbaseclip != 0) {
        err = output.write("Q\n");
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
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS *ps_job_ws = (JobWS *)ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    (void)copies;
    (void)page_sequence;
    (void)page_number;

    ws.m_countingPass = false;

#if PSDebugPageBox
    Output output(*ps_job_ws);
    MyError err = output.write("% pagebox_setup\n");
    if (err) {
        return err;
    }
#endif

    ps_job_ws->currentrect = core_job_ws->rectlist.head();
    ps_job_ws->jobbaseclip = 0;
    ps_job_ws->jobclipped = false;

    return pdf_begin_page(0, 0,
                          core_job_ws->pageSize.size.width.raw(),
                          core_job_ws->pageSize.size.height.raw(),
                          *ps_job_ws, psWS);
}

MyError pagebox_nextbox(uint32_t& copies,
                        uint32_t& rectId,
                        Geometry::Rect<OS::Unit>& box,
                        CoreWS& ws)
{
    MyError err;
    JobWS& job = (JobWS&)*ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSDebugPageBox
    Output output(job);
    if ((err = output.write("% pagebox_nextbox\n")) != nullptr)
        return err;
#endif

    UserRectangle *rect = job.currentrect;
    if (rect != nullptr)
        job.currentrect = rect->next();

    if (rect == nullptr) {
        if ((err = pagebox_clearclips(job)) != nullptr)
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
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS *ps_job_ws = (JobWS *)ws.currentJob();
    Output output(*ps_job_ws);
#if PSDebugPageBox
    MyError err = output.write("% pagebox_setmaxbox\n");
    if (err) {
        return err;
    }
#endif

    MyError err = pagebox_clearclips(*ps_job_ws);
    if (err) {
        return err;
    }

    err = output.write("q\n");
    if (err) {
        return err;
    }

    Rect<OS::Millipoint> rect(core_job_ws->pageSize.rect);

    Rect<OS::Unit> rectOS(rect.x0.toOSUnit(), rect.y0.toOSUnit(),
                          rect.x1.toOSUnit(), rect.y1.toOSUnit());
    if ((err = output.writeRect(rectOS)) != nullptr)
        return err;
    if ((err = output.write("W\nn\n")) != nullptr)
        return err;

    if ((err = output.write("q\n")) != nullptr)
        return err;

    if ((err = output_realspace(core_job_ws->userstransform[0], output)) != nullptr)
        return err;
    if ((err = output_realspace(core_job_ws->userstransform[1], output)) != nullptr)
        return err;
    if ((err = output_realspace(core_job_ws->userstransform[2], output)) != nullptr)
        return err;
    if ((err = output_realspace(core_job_ws->userstransform[3], output)) != nullptr)
        return err;

    Point<OS::Millipoint>& trans(core_job_ws->usersbottomleft);
    if ((err = output.writeSpace(trans.x.toOSUnit())) != nullptr)
        return err;
    if ((err = output.writeSpace(trans.y.toOSUnit())) != nullptr)
        return err;
    if ((err = output.write("cm\n")) != nullptr)
        return err;

    // Norcroft doesn't like the temporary in this one liner.
    // Rect<OS::Unit> box(Point<OS::Unit>(0, 0), core_job_ws->usersbox);

    Point<OS::Unit> zero(0, 0);
    Rect<OS::Unit> box(zero, core_job_ws->usersbox);
    if ((err = output.writeRect(box)) != nullptr)
        return err;
    if ((err = output.write("W\nn\n")) != nullptr)
        return err;

    ps_job_ws->jobbaseclip = 2;
    return nullptr;
}

MyError pagebox_cleartobg(CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentJob();
#if PSDebugPageBox
    JobWS& job = *(JobWS *)ws.currentJob();
    Output output(job);
    MyError err = output.write("% pagebox_cleartobg\n");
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
    JobWS *ps_job_ws = (JobWS *)ws.currentJob();
    Output output(*ps_job_ws);
#if PSDebugPageBox
    MyError err = output.write("% pagebox_setnewbox\n");
    if (err) {
        return err;
    }
#endif

    MyError err;
    
    if ((err = pagebox_setmaxbox(ws)) != nullptr)
        return err;
    if ((err = output.write("q\n")) != nullptr)
        return err;
    ps_job_ws->jobclipped = true;

    if ((err = output.writeRect(box)) != nullptr)
        return err;
    return output.write("W\nn\n");
}

/* PDF backend does not emit PS prologues. */
