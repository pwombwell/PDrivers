#include "Core/PDriver.h"

#include "Colour.h"
#include "Output.h"
#include "PDriverPDF.h"
#include "Private.h"

#include "Core/Device.h"
#include "Core/Job.h"
#include "Core/Workspace.h"

#include <stddef.h>

/* Page control and box generation routines for the PDF printer driver. */

static MyError pagebox_clearclips(JobWS& jobWS)
{
    MyError err = nullptr;
    Output& output(jobWS.output());

    if ((err = ensure_OScoords(output, jobWS)) != nullptr)
        return err;

    if (jobWS.jobclipped) {
        if ((err = output.write("Q\n")) != nullptr)
            return err;

        jobWS.jobclipped = false;
    }
    while (jobWS.jobbaseclip != 0) {
        if ((err = output.write("Q\n")) != nullptr)
            return err;

        jobWS.jobbaseclip -= 1;
    }
    return nullptr;
}


static MyError output_transformed_user_clip(CoreJobWS& coreJob,
                                            Output& output)
{
    Offset<OS::Unit> origin(coreJob.usersbottomleft.x.toOSUnit(),
                            coreJob.usersbottomleft.y.toOSUnit());
    Rect<OS::Unit> box(origin, coreJob.usersbox);

    MyError err;
    if ((err = output.writeRect(box)) != nullptr)
        return err;
    return output.write("W\nn\n");
}

MyError pagebox_setup(int32_t copies,
                      uint32_t page_sequence,
                      const char *page_number,
                      CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    JobWS& jobWS = (JobWS&)coreJob;
    (void)copies;
    (void)page_sequence;
    (void)page_number;

    ws.m_countingPass = false;

#if PSDebugPageBox
    Output& output(jobWS.output());
    MyError err = output.write("% pagebox_setup\n");
    if (err) {
        return err;
    }
#endif

    jobWS.currentrect = coreJob.rectlist.head();
    jobWS.jobbaseclip = 0;
    jobWS.jobclipped = false;
    jobWS.coordsystem = 0;

    return pdf_begin_page(Rect<PDF::Point>(0, 0,
                                           coreJob.pageSize.size.width,
                                           coreJob.pageSize.size.height),
                          jobWS);
}

MyError pagebox_nextbox(uint32_t& copies,
                        uint32_t& rectId,
                        Geometry::Rect<OS::Unit>& box,
                        CoreJobWS& coreJob)
{
    MyError err;
    JobWS& job = (JobWS&)coreJob;
#if PSDebugPageBox
    Output& output(job.output());
    if ((err = output.write("% pagebox_nextbox\n")) != nullptr)
        return err;
#endif

    UserRectangle *rect = job.currentrect;
    if (rect != nullptr)
        job.currentrect = rect->next();

    if (rect == nullptr) {
        if ((err = pagebox_clearclips(job)) != nullptr)
            return err;
        if ((err = pdf_end_page(job)) != nullptr)
            return err;

        copies = 0;

        return nullptr;
    }

    vdu5_changed(coreJob, (uint32_t)-1);

    job.usersbg = rect->rectanglebg;

    job.usersbottomleft = rect->rectbottomleft;

    job.userstransform = rect->recttransform;
    job.usersoffset = rect->rectoffset;
    job.usersbox = rect->rectbox;

    rectId = rect->rectangleid;
    box = Geometry::Rect<OS::Unit>(Offset<OS::Unit>(0,0), rect->rectbox);

    return nullptr;
}

MyError pagebox_setmaxbox(CoreJobWS& coreJob)
{
    MyError err;
    JobWS& jobWS = (JobWS&)coreJob;
    Output& output(jobWS.output());
#if PSDebugPageBox
    if ((err = output.write("% pagebox_setmaxbox\n")) != nullptr)
        return err;
#endif

    if ((err = pagebox_clearclips(jobWS)) != nullptr)
        return err;

    if ((err = output.write("q\n")) != nullptr)
        return err;

    Rect<OS::Millipoint> rect(coreJob.pageSize.rect);

    Rect<OS::Unit> rectOS(rect.x0.toOSUnit(), rect.y0.toOSUnit(),
                          rect.x1.toOSUnit(), rect.y1.toOSUnit());
    if ((err = output.writeRect(rectOS)) != nullptr)
        return err;
    if ((err = output.write("W\nn\n")) != nullptr)
        return err;

    if ((err = output.write("q\n")) != nullptr)
        return err;

    if ((err = output_transformed_user_clip(coreJob, output)) != nullptr)
        return err;

    jobWS.jobbaseclip = 2;
    return nullptr;
}

MyError pagebox_cleartobg(CoreJobWS& coreJob)
{
    MyError err;
#if PSDebugPageBox
    JobWS& job = (JobWS&)coreJob;
    Output& output(job.output());
    if ((err = output.write("% pagebox_cleartobg\n")) != nullptr)
        return err;
#endif

    if ((err = colour_setrealrgb(coreJob.usersbg, coreJob)) != nullptr)
        return err;

    return plot_fillclipbox(coreJob);
}

MyError pagebox_setnewbox(const Rect<OS::Unit>& box, CoreJobWS& coreJob)
{
    JobWS& jobWS = (JobWS&)coreJob;
#if PSDebugPageBox
    {
        Output& output(jobWS.output());
        MyError err = output.write("% pagebox_setnewbox\n");
        if (err) {
            return err;
        }
    }
#endif

    MyError err;

    if ((err = pagebox_setmaxbox(coreJob)) != nullptr)
        return err;

    Output& output(jobWS.output());
    if ((err = output.write("q\n")) != nullptr)
        return err;

    if ((err = output.writeRect(box)) != nullptr)
        return err;
    if ((err = output.write("W\nn\n")) != nullptr)
        return err;

    jobWS.jobclipped = true;
    return nullptr;
}

/* PDF backend does not emit PS prologues. */
