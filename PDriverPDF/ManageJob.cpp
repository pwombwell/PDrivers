#include "Core/PDriver.h"
#include "ManageJob.h"

#include "JobWS.h"
#include "Output.h"
#include "PDriverPDF.h"
#include "Private.h"

#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <stddef.h>
#include <string.h>

static const char for_name[] = "PDriver$For";
static const char address_name[] = "PDriver$Address";

/* Subroutine to initialise the 'pixelvalues' table if necessary.
 * V will be clear on entry to this routine - guaranteed by managejob_allocate.
 */
static void managejob_allocate_inittable(uint32_t* pixelvalues) {
    uint32_t r4 = 3;
    for (int32_t r1 = 255; r1 >= 0; --r1) {
        uint32_t r2 = r4 & (uint32_t)r1;
        r2 = r2 + (r2 << 2);
        r2 = r2 + (r2 << 4);
        uint32_t r3 = r2 << 8;

        r2 = r4 & ((uint32_t)r1 >> 2);
        r2 = r2 + (r2 << 2);
        r2 = r2 + (r2 << 4);
        r3 |= (r2 << 16);

        r2 = r4 & ((uint32_t)r1 >> 4);
        r2 = r2 + (r2 << 2);
        r2 = r2 + (r2 << 4);
        r3 |= (r2 << 24);

        r2 = r4 & ((uint32_t)r1 >> 6);
        if (r2 != 3) {
            r3 |= 0xFFu;
        }
        pixelvalues[r1] = r3;
    }
}

CoreJobWS* managejob_allocate(FileHandle file, bool illustration, CoreWS& ws)
{
    bool colour = ws.globalInfo.isColour();

    JobWS* job = colour ? (JobWS*)new ColourJobWS(file, illustration, ws)
                        : new JobWS(file, illustration, ws);
    if (job == nullptr)
        return nullptr;

    if (colour)
        managejob_allocate_inittable(job->getPixelValuesTable());

    return job;
}

void managejob_destroy(CoreJobWS* coreJob)
{
    if (coreJob == nullptr)
        return;

    JobWS& job(*(JobWS*)coreJob);
    if (job.info.isColour())
        delete (ColourJobWS*)coreJob;
    else
        delete (JobWS*)coreJob;

    return;
}

MyError managejob_init(const char* title, CoreJobWS& coreJob, CoreWS& ws)
{
    (void)ws;
    JobWS& job(toJobWS(coreJob));
    MyError err;

#if PSDebugManageJ
    Output output(job);

    if ((err = output.write("% managejob_init\n")) != nullptr)
        return err;
#endif

    /* PDF output never uses CTRL-D/prologues. */
    job.jobusectrld = 0;
    job.jobverbose = 0;
    job.jobaccents = 0;
    job.joblevel2 = 0;

    job.m_context.reset();
    job.jobclipped = false;
    job.jobbaseclip = 0;

    /* Initialise the list of declared fonts to "no list". */
    job.declaredfonts.empty();

    /* No PostScript prologue in PDF output. */
    job.sendprologue = 0;

    /* Zero the font mapping table. */
    job.clearMappedFonts();

    /* VDU5 character cache starts empty. */
    memset(job.vducharsdefined, 0, sizeof(job.vducharsdefined));
    memset(job.vduchardata, 0, sizeof(job.vduchardata));

    /* Initialise bput workspace. */
    OutputBuffer::reset();

    if ((err = pdf_begin_document(job, title)) != nullptr)
        return err;

    return nullptr;
}

MyError managejob_finalise(CoreJobWS& coreJob)
{
    MyError err;
    JobWS& job(toJobWS(coreJob));

#if PSDebugManageJ
    Output output(job);
    if ((err = output.write("% managejob_finalise\n")) != nullptr)
        return err;
#endif

    err = pdf_end_document(job);

    /* Now free the list of declared fonts. */
    job.declaredfonts.empty();
    job.m_pdfDocument.freeDynamicStorage();

    return err;
}

MyError managejob_suspend(CoreJobWS& job)
{
    PDriverWS& psWS = (PDriverWS&)CoreWS::instance();
    return bput_flush(psWS);
}

MyError managejob_resume(CoreJobWS& job)
{
    return nullptr;
}

MyError managejob_abort(CoreJobWS& job)
{
    // Set the output stream to 0 if the job is aborted.
    return XOS_Args(3, job.jobhandle, 0);
}
