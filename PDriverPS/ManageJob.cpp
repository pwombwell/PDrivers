#include "Core/PDriver.h"
#include "ManageJob.h"

#include "GlobalWS.h"
#include "JobWS.h"
#include "Output.h"
#include "PDriverPS.h"
#include "PageBox.h"
#include "Private.h"

#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <stddef.h>
#include <string.h>

extern const char epilogue_filename[];

inline bool varExists(const char* name) {
    return OS::readVarValSize(name, OS::VarType_String) != 0;
}

enum FontSupplied { FontSupplied_yes, FontSupplied_no };
static MyError managejob_outputfontcomment(FontSupplied supplied,
                                           Output& output,
                                           PDriverWS& psWS)
{
    MyError err;

    if ((err = output.write("%%Document")) != nullptr)
        return err;
    if (supplied == FontSupplied_yes) {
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
        if (err) {
            break;
        }
        if (size != 0) {
            break;
        }

        uint32_t entry_flags = enumRecord->word;
        const char* name = enumRecord->riscosName;

        if (supplied == 0) {
            if (entry_flags != PDriverMiscOp_PS_DF) {
                continue;
            }
        } else {
            if (entry_flags != PDriverMiscOp_PS_DSF) {
                continue;
            }
        }

        if (line != 0) {
            if ((err = output.write("%%+ ")) != nullptr)
                break;
        }
        line++;

        if ((err = output_string(name, 32, 126, output)) != nullptr)
            break;
        if ((err = output.write('\n')) != nullptr)
            break;
    }

    if (err) {
        return err;
    }

    return output.write('\n');
}

CoreJobWS* managejob_allocate(FileHandle file, bool illustration, CoreWS& ws)
{
    JobWS* job;

    if (ws.globalInfo.isColour())
        job = new ColourJob(file, illustration, ws);
    else
        job = new JobWS(file, illustration, ws);

    if (!job)
        return nullptr;

    return job;
}

void managejob_destroy(CoreJobWS* coreJob)
{
    delete coreJob;
}

MyError managejob_init(const char *title, CoreJobWS& coreJobWS)
{
    MyError err;
    JobWS& job = toJobWS(coreJobWS);
    PDriverWS& psWS = PDriverWS::instance();

    job.document() = PS::Document(!job.illustrationjob,
                                  psWS.globalverbose != 0,
                                  psWS.globalaccents != 0,
                                  psWS.globallevel2 != 0);

    Output& output(job.output());

#if PSDebugManageJ
    if ((err = output.write("% managejob_init\n")) != nullptr)
        return err;
#endif

    /* Output print job header comments. */
    if ((err = output.write("%!PS-Adobe-2.0")) != nullptr)
        return err;
    if (coreJobWS.illustrationjob != 0) {
        if ((err = output.write(" EPSF-1.2")) != nullptr)
            return err;
    }
    if ((err = output.write('\n')) != nullptr)
        return err;

    if ((err = output.write("%%Creator: RISC OS PDriverPS $Module_FullVersion")) != nullptr)
        return err;
    if ((err = output.write('\n')) != nullptr)
        return err;

    if ((err = output.write("%%CreationDate: ")) != nullptr)
        return err;
    if ((err = output_variable("Sys$Time", output)) != nullptr)
        return err;
    if ((err = output.write(" ")) != nullptr)
        return err;
    if ((err = output_variable("Sys$Date", output)) != nullptr)
        return err;
    if ((err = output.write(" ")) != nullptr)
        return err;
    if ((err = output_variable("Sys$Year", output)) != nullptr)
        return err;
    if ((err = output.write('\n')) != nullptr)
        return err;

    /* Next the title string pointed to by R1, if it exists. */
    if (title != nullptr) {
        if ((err = output.write("%%Title: ")) != nullptr)
            return err;
        if ((err = output_string(title, 32, 126, output)) != nullptr)
            return err;
        if ((err = output.write('\n')) != nullptr)
            return err;
    }

    /* Now the intended recipient in PDriver$For, if it exists. */
    if (varExists("PDriver$For")) {
        if ((err = output_gstring("%%For: <PDriver$For>", output)) != nullptr)
            return err;
        if ((err = output.write('\n')) != nullptr)
            return err;
    }

    /* And the intended address/routing in PDriver$Address, if that exists. */
    if (varExists("PDriver$Address")) {
        if ((err = output_gstring("%%Routing: <PDriver$Address>", output)) != nullptr)
            return err;
        if ((err = output.write('\n')) != nullptr)
            return err;
    }

    if ((err = output.write("%%Pages: (atend)")) != nullptr)
        return err;
    if ((err = output.write('\n')) != nullptr)
        return err;
    if ((err = output.write("%%BoundingBox: (atend)")) != nullptr)
        return err;
    if ((err = output.write('\n')) != nullptr)
        return err;
    if ((err = output.write("%%DocumentFonts: (atend)")) != nullptr)
        return err;
    if ((err = output.write('\n')) != nullptr)
        return err;
    if ((err = output.write("%%DocumentSuppliedFonts: (atend)")) != nullptr)
        return err;
    if ((err = output.write('\n')) != nullptr)
        return err;

    return nullptr;
}

MyError managejob_finalise(CoreJobWS& coreJob)
{
    JobWS& job = toJobWS(coreJob);
    CoreWS& ws = CoreWS::instance();
    PDriverWS& psWS = ws.toPDriverWS();
    PS::Document& document(job.document());
    MyError err;

    Output& output(job.output());

#if PSDebugManageJ
    if ((err = output.write("% managejob_finalise\n")) != nullptr)
        return err;
#endif

    /* Start the trailer section. */
    if ((err = output.write("%%Trailer")) != nullptr)
        return err;
    if ((err = output.write('\n')) != nullptr)
        return err;

    /* Give the number of pages produced. */
    if ((err = output.write("%%Pages: ")) != nullptr)
        return err;
    if ((err = output.write(job.numberofpages)) != nullptr)
        return err;
    if ((err = output.write('\n')) != nullptr)
        return err;

    /* Give the resulting bounding box (or null if nothing printed). */
    Rect<PS::Unit> bounds(document.boundingBoxOrEmpty());

    if ((err = output.write("%%BoundingBox: ")) != nullptr)
        return err;
    if ((err = output.writeCoordPair(bounds.bottomLeft())) != nullptr)
        return err;
    if ((err = output.writeCoordSpace(bounds.x1)) != nullptr)
        return err;
    if ((err = output.writeCoord(bounds.y1)) != nullptr)
        return err;
    if ((err = output.write('\n')) != nullptr)
        return err;

    /* Output the DocumentFonts stuff (if not verbose). */
    if (document.fonts().hasDeclaredFontEntries()) {
        if ((err = managejob_outputfontcomment(FontSupplied_no, output, psWS)) != nullptr)
            return err;
        if ((err = managejob_outputfontcomment(FontSupplied_yes, output, psWS)) != nullptr)
            return err;
    }

    /* Output the Epilogue file (if present) - ignore errors. */
    if (err == nullptr) {
        (void)pagebox_insertfile(epilogue_filename, job);
    }

    /* And terminate with a CTRL-D if required. */
    if (document.useCtrlD()) {
        if ((err = output.write(4)) != nullptr)
            return err;
    }

    /* Now free the list of declared fonts. */
    err = document.fonts().freeDynamicStorage();
    if (err)
        return err;

    /* Make sure output is flushed. */
    return output.flush();
}

MyError managejob_suspend(CoreJobWS& job)
{
    // Must not produce printer output, yet this clearly can...
    Output& output(toJobWS(job).output());

    return output.flush();
}

MyError managejob_resume(CoreJobWS& job)
{
    return nullptr;
}

MyError managejob_abort(CoreJobWS& job)
{
    // Set the file extent to 0 if the job is aborted.
    return nullptr; // FIXME: OS::setExtent(job.jobhandle, 0);
}
