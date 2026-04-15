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
static void managejob_allocate_inittable(uint32_t *pixelvalues) {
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

static MyError managejob_outputfontcomment(bool supplied,
                                                   PDriverWS& psWS)
{
    MyError err;

    Output output(psWS);

    if ((err = output.write("%%Document")) != nullptr)
        return err;
    if (supplied) {
        if ((err = output.write("Supplied")) != nullptr)
            return err;
    }
    if ((err = output.write("Fonts: ")) != nullptr)
        return err;

    FontBlockEnumerationRecord* enumRecord =
        (FontBlockEnumerationRecord*)psWS.globaltempws.fontPlotting.enumeration_buf;
    uint32_t handle_state = 0;
    uint32_t flags_state = 0;
    uint32_t line = 0;

    for (;;) {
        uint32_t size = 12;
        err = XPDriver_MiscOp(2, enumRecord, &size, &handle_state, &flags_state);
        if (err)
            break;
        
        if (size != 0) 
            break;


        uint32_t entryWord = enumRecord->word;
        const char* name = enumRecord->riscosName;

        if (!supplied) {
            if (entryWord != PDriverMiscOp_PS_DF)
                continue;
        } else {
            if (entryWord != PDriverMiscOp_PS_DSF)
                continue;
        }

        if (line != 0) {
            err = output.write("%%+ ");
            if (err) {
                break;
            }
        }
        line++;

        err = output.writeString(name, 32, 126);
        if (err) {
            break;
        }
        err = output.write('\n');
        if (err) {
            break;
        }
    }

    if (err) {
        return err;
    }

    return output.write('\n');
}

CoreJobWS* managejob_allocate(FileHandle file, bool illustration, CoreWS& ws)
{
    bool colour = !!(ws.globalInfo.features & PDriverInfo::Colour_Colour);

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
    if (!!(job.info.features & PDriverInfo::Colour_Colour))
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

MyError managejob_finalise(CoreJobWS *coreJobWS,
                                   CoreWS& ws)
{
    if (coreJobWS == nullptr)
        return nullptr;

    JobWS& jobWS(toJobWS(*coreJobWS));
    PDriverWS& psWS = (PDriverWS&)ws;
    MyError err;

#if PSDebugManageJ
    Output output(jobWS);
    err = output.write("% managejob_finalise\n");
    if (err) {
        return err;
    }
#endif

    err = pdf_end_document(jobWS, psWS);

    /* Now free the list of declared fonts. */
    jobWS.declaredfonts.empty();
    jobWS.m_pdfDocument.freeDynamicStorage();

    if (err != nullptr)
        return err;
    return nullptr;
}

MyError managejob_suspend(CoreJobWS *jobWS, CoreWS& ws)
{
    (void)jobWS;

    PDriverWS& psWS = (PDriverWS&)ws;
    return bput_flush(psWS);
}

MyError managejob_resume(CoreJobWS*, CoreWS&)
{
    return nullptr;
}

MyError managejob_abort(CoreJobWS *jobWS, CoreWS& ws)
{
    (void)ws;

    if (jobWS == nullptr)
        return nullptr;

    /* Set the output stream to 0 if the job is aborted. */
    int32_t handle = (int32_t)jobWS->jobhandle;
    return XOS_Args(3, handle, 0);
}
