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

#include "RLib/OS/File.h"

#include <stddef.h>
#include <string.h>

static const char for_name[] = "PDriver$For";
static const char address_name[] = "PDriver$Address";

CoreJobWS* managejob_allocate(FileHandle file, bool illustration, CoreWS& ws)
{
    PDriverWS& psWS(static_cast<PDriverWS&>(ws));
    JobWS* job;

    // PDF should probably assume always colour, and have a flag to switch
    // to monochrome.
    if (ws.globalInfo.isColour())
        job = new ColourJob(file, illustration, psWS);
    else
        job = new JobWS(file, illustration, psWS);

    if (!job)
        return nullptr;

    return job;
}

void managejob_destroy(CoreJobWS* coreJob)
{
    delete coreJob;
}

MyError managejob_init(const char* title, CoreJobWS& coreJob)
{
    JobWS& job(toJobWS(coreJob));

    return job.init(title);
}

MyError managejob_finalise(CoreJobWS& coreJob)
{
    MyError err;
    JobWS& job(toJobWS(coreJob));

#if PSDebugManageJ
    Output& output(job.output());
    if ((err = output.str("% managejob_finalise\n")) != nullptr)
        return err;
#endif

    return pdf_end_document(job);
}

MyError managejob_suspend(CoreJobWS& job)
{
    Output& output(toJobWS(job).output());
    return output.flush();
}

MyError managejob_resume(CoreJobWS& job)
{
    return nullptr;
}

MyError managejob_abort(CoreJobWS& job)
{
    // Clear the output stream so a background print job does not send
    // queued pages after an abort.
    return OS::setExtent(job.jobhandle, 0);
}
