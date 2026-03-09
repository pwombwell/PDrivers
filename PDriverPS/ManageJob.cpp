#include "Core/PDriver.h"
#include "ManageJob.h"

#include "GlobalWS.h"
#include "JobWS.h"
#include "PDriverPS.h"
#include "PageBox.h"
#include "Private.h"

#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <stddef.h>
#include <string.h>

extern const uint32_t PDriverMiscOp_PS_DF;
extern const uint32_t PDriverMiscOp_PS_DSF;

extern const char epilogue_filename[];

static bool varExists(const char *name) {
    int32_t len, context;
    OS::VarType type = OS::VarType_String;
    _kernel_oserror *err = OS::xreadVarValSize(name, 0, type, len, context, type);
    if (err)
        return 0;

    return len != 0;
}

static _kernel_oserror* managejob_heapFail(const CoreWS& ws)
{
    return LookupSingle(*(CoreWS*)&ws, ErrorBlock_HeapFail_Alloc);
}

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

static _kernel_oserror *managejob_outputfontcomment(uint32_t supplied,
                                                   PDriverWS& psWS)
{
    _kernel_oserror *err;

    err = output_immstring("%%Document", psWS);
    if (err) {
        return err;
    }
    if (supplied != 0) {
        err = output_immstring("Supplied", psWS);
        if (err) {
            return err;
        }
    }
    err = output_immstring("Fonts: ", psWS);
    if (err) {
        return err;
    }

    uint8_t *enum_buf = (uint8_t *)psWS.globaltempws.fontPlotting.enumeration_buf;
    uint32_t handle_state = 0;
    uint32_t flags_state = 0;
    uint32_t line = 0;

    for (;;) {
        uint32_t size = 12;
        err = XPDriver_MiscOp(2, enum_buf, &size, &handle_state, &flags_state);
        if (err) {
            break;
        }
        if (size != 0) {
            break;
        }

        uint32_t entry_flags = *(const uint32_t *)(enum_buf + 8);
        const char *name = (const char *)(uintptr_t)(*(const uint32_t *)(enum_buf + 0));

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
            err = output_immstring("%%+ ", psWS);
            if (err) {
                break;
            }
        }
        line++;

        err = output_string(name, 32, 126, psWS);
        if (err) {
            break;
        }
        err = output_character('\n', psWS);
        if (err) {
            break;
        }
    }

    if (err) {
        return err;
    }

    return output_character('\n', psWS);
}

_kernel_oserror* managejob_allocate(const CoreWS& ws,
                                    CoreJobWS*& jobWS)
{
    PDriverWS& psWS = (PDriverWS&)ws;
    bool colour = !!(ws.globalInfo.features & PDriverInfo::Colour_Colour);

    JobWS* ps_job_ws = colour
        ? (JobWS*)new ColourJobWS(psWS.m_sharedOutput)
        : new JobWS(psWS.m_sharedOutput);
    if (ps_job_ws == nullptr)
        return managejob_heapFail(ws);

    jobWS = ps_job_ws;

    if (colour)
        managejob_allocate_inittable(ps_job_ws->getPixelValuesTable());

    return nullptr;
}

_kernel_oserror* managejob_destroy(CoreJobWS* coreJobWS)
{
    if (coreJobWS == nullptr)
        return nullptr;

    JobWS& jobWS(toJobWS(*coreJobWS));
    if (jobWS.hasPixelValuesTable())
        delete (ColourJobWS*)&jobWS;
    else
        delete &jobWS;

    return nullptr;
}

_kernel_oserror *managejob_init(const char *title,
                               CoreJobWS& coreJobWS,
                               CoreWS& ws)
{
    JobWS *ps_job_ws = &toJobWS(coreJobWS);
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err;

#if PSDebugManageJ
    err = output_immstring("% managejob_init\n", psWS);
    if (err) {
        return err;
    }
#endif

    /* Record whether this job requires a CTRL-D at its end. */
    if (coreJobWS.illustrationjob == 0) {
        ps_job_ws->jobusectrld = 0xFF;
    } else {
        ps_job_ws->jobusectrld = 0;
    }

    /* Record the prologue verbosity. */
    ps_job_ws->jobverbose = psWS.globalverbose;

    /* Record whether accent generation is needed. */
    ps_job_ws->jobaccents = psWS.globalaccents;

    /* Record whether Level 2. */
    ps_job_ws->joblevel2 = psWS.globallevel2;

    /* Current colour is unknown. */
    ps_job_ws->currentcolptr = (uint32_t)(uintptr_t)&ps_job_ws->currentcols[0];
    ps_job_ws->currentcols[0] = 0xFFFFFFFFu;

    /* Initialise the list of declared fonts to "no list". */
    ps_job_ws->declaredfonts.init();

    /* Initialise the flag that says we should send a prologue out to TRUE. */
    ps_job_ws->sendprologue = 0xFFu;

#if PSTextSpeedUps
    /* Current font is unknown. */
    ps_job_ws->currentfontptr = &ps_job_ws->currentfonts[0];
    ps_job_ws->currentfonts[0] = 0xFFFFFFFFu;
#endif

    /* Zero the font mapping table. */
    memset(ps_job_ws->fontmapping, 0, sizeof(ps_job_ws->fontmapping));

    /* Initialise bput and ASCII85 workspaces. */
    ps_job_ws->sharedOutput().reset();

    /* Output print job header comments. */
    err = (output_immstring)("%!PS-Adobe-2.0", psWS);
    if (err) {
        return err;
    }
    if (coreJobWS.illustrationjob != 0) {
        err = output_immstring(" EPSF-1.2", psWS);
        if (err) {
            return err;
        }
    }
    err = output_character('\n', psWS);
    if (err) {
        return err;
    }

    err = output_immstring("%%Creator: RISC OS PDriverPS $Module_FullVersion", psWS);
    if (err) {
        return err;
    }
    err = output_character('\n', psWS);
    if (err) {
        return err;
    }

    err = output_immstring("%%CreationDate: ", psWS);
    if (err) {
        return err;
    }
    err = output_variable("Sys$Time", psWS);
    if (err) {
        return err;
    }
    err = output_immstring(" ", psWS);
    if (err) {
        return err;
    }
    err = output_variable("Sys$Date", psWS);
    if (err) {
        return err;
    }
    err = output_immstring(" ", psWS);
    if (err) {
        return err;
    }
    err = output_variable("Sys$Year", psWS);
    if (err) {
        return err;
    }
    err = output_character('\n', psWS);
    if (err) {
        return err;
    }

    /* Next the title string pointed to by R1, if it exists. */
    if (title != nullptr) {
        err = output_immstring("%%Title: ", psWS);
        if (err) {
            return err;
        }
        err = output_string(title, 32, 126, psWS);
        if (err) {
            return err;
        }
        err = output_character('\n', psWS);
        if (err) {
            return err;
        }
    }

    /* Now the intended recipient in PDriver$For, if it exists. */
    if (varExists("PDriver$For")) {
        err = output_gstring("%%For: <PDriver$For>", psWS);
        if (err) {
            return err;
        }
        err = output_character('\n', psWS);
        if (err) {
            return err;
        }
    }

    /* And the intended address/routing in PDriver$Address, if that exists. */
    if (varExists("PDriver$Address")) {
        err = output_gstring("%%Routing: <PDriver$Address>", psWS);
        if (err) {
            return err;
        }
        err = output_character('\n', psWS);
        if (err) {
            return err;
        }
    }

    err = output_immstring("%%Pages: (atend)", psWS);
    if (err) {
        return err;
    }
    err = output_character('\n', psWS);
    if (err) {
        return err;
    }
    err = output_immstring("%%BoundingBox: (atend)", psWS);
    if (err) {
        return err;
    }
    err = output_character('\n', psWS);
    if (err) {
        return err;
    }
    err = output_immstring("%%DocumentFonts: (atend)", psWS);
    if (err) {
        return err;
    }
    err = output_character('\n', psWS);
    if (err) {
        return err;
    }
    err = output_immstring("%%DocumentSuppliedFonts: (atend)", psWS);
    if (err) {
        return err;
    }
    err = output_character('\n', psWS);
    if (err) {
        return err;
    }

    /* Initialise job bounding boxes. */
    ps_job_ws->jobboundingbox[0] = (int32_t)0x7FFFFFFF;
    ps_job_ws->jobboundingbox[1] = (int32_t)0x7FFFFFFF;
    ps_job_ws->jobboundingbox[2] = (int32_t)0x80000000u;
    ps_job_ws->jobboundingbox[3] = (int32_t)0x80000000u;

    return nullptr;
}

_kernel_oserror *managejob_finalise(CoreJobWS *job_ws,
                                   CoreWS& ws)
{
    if (job_ws == nullptr) {
        return nullptr;
    }
    JobWS *ps_job_ws = (JobWS *)job_ws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err;

#if PSDebugManageJ
    err = (output_immstring)("% managejob_finalise\n", psWS);
    if (err) {
        return err;
    }
#endif

    /* Start the trailer section. */
    err = (output_immstring)("%%Trailer", psWS);
    if (err) {
        return err;
    }
    err = (output_character)('\n', psWS);
    if (err) {
        return err;
    }

    /* Give the number of pages produced. */
    err = (output_immstring)("%%Pages: ", psWS);
    if (err) {
        return err;
    }
    err = (output_number)((int32_t)job_ws->numberofpages, psWS);
    if (err) {
        return err;
    }
    err = (output_character)('\n', psWS);
    if (err) {
        return err;
    }

    /* Give the resulting bounding box (or null if nothing printed). */
    int32_t left = ps_job_ws->jobboundingbox[0];
    int32_t bottom = ps_job_ws->jobboundingbox[1];
    int32_t right = ps_job_ws->jobboundingbox[2];
    int32_t top = ps_job_ws->jobboundingbox[3];

    if (left > right) {
        left = 0;
        bottom = 0;
        right = 0;
        top = 0;
    }

    err = output_immstring("%%BoundingBox: ", psWS);
    if (err) {
        return err;
    }
    err = output_coordpair(left, bottom, psWS);
    if (err) {
        return err;
    }
    err = output_numberspace(right, psWS);
    if (err) {
        return err;
    }
    err = output_number(top, psWS);
    if (err) {
        return err;
    }
    err = output_character('\n', psWS);
    if (err) {
        return err;
    }

    /* Output the DocumentFonts stuff (if not verbose). */
    if (ps_job_ws->declaredfonts.head() != nullptr) {
        err = managejob_outputfontcomment(0, psWS);
        if (err) {
            return err;
        }
        err = managejob_outputfontcomment(1, psWS);
        if (err) {
            return err;
        }
    }

    /* Output the Epilogue file (if present) - ignore errors. */
    if (err == nullptr) {
        (void)pagebox_insertfile(epilogue_filename, ws);
    }

    /* And terminate with a CTRL-D if required. */
    if (ps_job_ws->jobusectrld != 0) {
        err = (output_character)(4, psWS);
        if (err) {
            return err;
        }
    }

    /* Now free the list of declared fonts. */
    err = ps_job_ws->declaredfonts.empty();
    if (err)
        return err;

    /* Make sure output is flushed. */
    err = bput_flush(*ps_job_ws);
    return err;
}

_kernel_oserror *managejob_suspend(CoreJobWS *job_ws,
                                  CoreWS& ws)
{
    (void)ws;
    return bput_flush(toJobWS(*job_ws));
}

void managejob_resume(CoreJobWS *job_ws,
                      CoreWS& ws)
{
    (void)job_ws;
    (void)ws;
}

_kernel_oserror *managejob_abort(CoreJobWS *job_ws,
                                CoreWS& ws)
{
    (void)ws;
    if (job_ws == nullptr) {
        return nullptr;
    }
    /* Set the output stream to 0 if the job is aborted. */
    int32_t handle = (int32_t)job_ws->jobhandle;
    return XOS_Args(3, handle, 0);
}
