#include "PDriverPS/ManageJob.h"

#include <stddef.h>
#include <string.h>

#include "PDriverPS/PDriverPS.h"
#include "PDriverPS/PageBox.h"
#include "PDriverPS/Private.h"
#include "Core/OS.h"

extern const uint32_t PDriverMiscOp_PS_DF;
extern const uint32_t PDriverMiscOp_PS_DSF;
extern const uint32_t ModHandReason_Claim;
extern const uint32_t ModHandReason_Free;

extern const char epilogue_filename[];

static const char for_name[] = "PDriver$For";
static const char address_name[] = "PDriver$Address";

static int var_exists(const char *name) {
    int32_t len = -1;
    _kernel_oserror *err = XOS_ReadVarVal(name, NULL, &len, 0);
    if (err) {
        return 0;
    }
    return len != 0;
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
                                                   PDriverPSGlobalWorkspace *ps_ws)
{
    _kernel_oserror *err;

    err = output_immstring("%%Document", ps_ws);
    if (err) {
        return err;
    }
    if (supplied != 0) {
        err = output_immstring("Supplied", ps_ws);
        if (err) {
            return err;
        }
    }
    err = output_immstring("Fonts: ", ps_ws);
    if (err) {
        return err;
    }

    uint8_t *enum_buf = (uint8_t *)ps_ws->globaltempws.fontPlotting.enumeration_buf;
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
            err = output_immstring("%%+ ", ps_ws);
            if (err) {
                break;
            }
        }
        line++;

        err = output_string(name, 32, 126, ps_ws);
        if (err) {
            break;
        }
        err = output_character('\n', ps_ws);
        if (err) {
            break;
        }
    }

    if (err) {
        return err;
    }

    return output_character('\n', ps_ws);
}

_kernel_oserror *managejob_allocate(const CoreGlobalWorkspace *core_ws,
                                   CoreJobWorkspace **job_ws_out) {
    bool colour = !!(core_ws->globalInfo.features & PDriverInfo::Colour_Colour);

    const size_t base_size = offsetof(PDriverPSJobWorkspace, pixelvalues);
    uint32_t size = (uint32_t)base_size;
    if (colour) {
        size += (uint32_t)(256u * sizeof(uint32_t));
    }

    void *block = NULL;
    _kernel_oserror *err = XOS_Module(ModHandReason_Claim, NULL, size, &block);
    if (err) {
        return err;
    }

    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)block;
    CoreJobWorkspace *job_ws = &ps_job_ws->core;

    if (job_ws_out) {
        *job_ws_out = job_ws;
    }

    if (colour) {
        managejob_allocate_inittable(ps_job_ws->pixelvalues);
    }

    return NULL;
}

_kernel_oserror *managejob_init(const char *title,
                               CoreJobWorkspace *job_ws,
                               CoreGlobalWorkspace *core_ws) {
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err;

#if PSDebugManageJ
    err = output_immstring(handle, ps_ws, "% managejob_init\n");
    if (err) {
        return err;
    }
#endif

    /* Record whether this job requires a CTRL-D at its end. */
    if (job_ws->illustrationjob == 0) {
        ps_job_ws->jobusectrld = 0xFF;
    } else {
        ps_job_ws->jobusectrld = 0;
    }

    /* Record the prologue verbosity. */
    ps_job_ws->jobverbose = ps_ws->globalverbose;

    /* Record whether accent generation is needed. */
    ps_job_ws->jobaccents = ps_ws->globalaccents;

    /* Record whether Level 2. */
    ps_job_ws->joblevel2 = ps_ws->globallevel2;

    /* Current colour is unknown. */
    ps_job_ws->currentcolptr = (uint32_t)(uintptr_t)&ps_job_ws->currentcols[0];
    ps_job_ws->currentcols[0] = 0xFFFFFFFFu;

    /* Initialise the list of declared fonts to "no list". */
    ps_job_ws->declaredfonts = 0xFFFFFFFFu;

    /* Initialise the flag that says we should send a prologue out to TRUE. */
    ps_job_ws->sendprologue = 0xFFu;

#if PSTextSpeedUps
    /* Current font is unknown. */
    ps_job_ws->currentfontptr = &ps_job_ws->currentfonts[0];
    ps_job_ws->currentfonts[0] = 0xFFFFFFFFu;
#endif

    /* Zero the font mapping table. */
    memset(ps_job_ws->fontmapping, 0, sizeof(ps_job_ws->fontmapping));

    /* Initialise bput buffering. */
    ps_ws->bputNbuff = 0;

    /* Output print job header comments. */
    err = (output_immstring)("%!PS-Adobe-2.0", ps_ws);
    if (err) {
        return err;
    }
    if (job_ws->illustrationjob != 0) {
        err = output_immstring(" EPSF-1.2", ps_ws);
        if (err) {
            return err;
        }
    }
    err = output_character('\n', ps_ws);
    if (err) {
        return err;
    }

    err = output_immstring("%%Creator: RISC OS PDriverPS $Module_FullVersion", ps_ws);
    if (err) {
        return err;
    }
    err = output_character('\n', ps_ws);
    if (err) {
        return err;
    }

    err = output_immstring("%%CreationDate: ", ps_ws);
    if (err) {
        return err;
    }
    err = output_variable("Sys$Time", ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring(" ", ps_ws);
    if (err) {
        return err;
    }
    err = output_variable("Sys$Date", ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring(" ", ps_ws);
    if (err) {
        return err;
    }
    err = output_variable("Sys$Year", ps_ws);
    if (err) {
        return err;
    }
    err = output_character('\n', ps_ws);
    if (err) {
        return err;
    }

    /* Next the title string pointed to by R1, if it exists. */
    if (title != NULL) {
        err = output_immstring("%%Title: ", ps_ws);
        if (err) {
            return err;
        }
        err = output_string(title, 32, 126, ps_ws);
        if (err) {
            return err;
        }
        err = output_character('\n', ps_ws);
        if (err) {
            return err;
        }
    }

    /* Now the intended recipient in PDriver$For, if it exists. */
    if (var_exists(for_name)) {
        err = output_gstring("%%For: <PDriver$For>", ps_ws);
        if (err) {
            return err;
        }
        err = output_character('\n', ps_ws);
        if (err) {
            return err;
        }
    }

    /* And the intended address/routing in PDriver$Address, if that exists. */
    if (var_exists(address_name)) {
        err = output_gstring("%%Routing: <PDriver$Address>", ps_ws);
        if (err) {
            return err;
        }
        err = output_character('\n', ps_ws);
        if (err) {
            return err;
        }
    }

    err = output_immstring("%%Pages: (atend)", ps_ws);
    if (err) {
        return err;
    }
    err = output_character('\n', ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("%%BoundingBox: (atend)", ps_ws);
    if (err) {
        return err;
    }
    err = output_character('\n', ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("%%DocumentFonts: (atend)", ps_ws);
    if (err) {
        return err;
    }
    err = output_character('\n', ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("%%DocumentSuppliedFonts: (atend)", ps_ws);
    if (err) {
        return err;
    }
    err = output_character('\n', ps_ws);
    if (err) {
        return err;
    }

    /* Initialise job bounding boxes. */
    ps_job_ws->jobboundingbox[0] = (int32_t)0x7FFFFFFF;
    ps_job_ws->jobboundingbox[1] = (int32_t)0x7FFFFFFF;
    ps_job_ws->jobboundingbox[2] = (int32_t)0x80000000u;
    ps_job_ws->jobboundingbox[3] = (int32_t)0x80000000u;

    return NULL;
}

_kernel_oserror *managejob_finalise(CoreJobWorkspace *job_ws,
                                   CoreGlobalWorkspace *core_ws) {
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err;

#if PSDebugManageJ
    err = (output_immstring)("% managejob_finalise\n", ps_ws);
    if (err) {
        return err;
    }
#endif

    /* Start the trailer section. */
    err = (output_immstring)("%%Trailer", ps_ws);
    if (err) {
        return err;
    }
    err = (output_character)('\n', ps_ws);
    if (err) {
        return err;
    }

    /* Give the number of pages produced. */
    err = (output_immstring)("%%Pages: ", ps_ws);
    if (err) {
        return err;
    }
    err = (output_number)((int32_t)job_ws->numberofpages, ps_ws);
    if (err) {
        return err;
    }
    err = (output_character)('\n', ps_ws);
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

    err = output_immstring("%%BoundingBox: ", ps_ws);
    if (err) {
        return err;
    }
    err = output_coordpair(left, bottom, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(right, ps_ws);
    if (err) {
        return err;
    }
    err = output_number(top, ps_ws);
    if (err) {
        return err;
    }
    err = output_character('\n', ps_ws);
    if (err) {
        return err;
    }

    /* Output the DocumentFonts stuff (if not verbose). */
    if ((int32_t)ps_job_ws->declaredfonts >= 0) {
        err = managejob_outputfontcomment(0, ps_ws);
        if (err) {
            return err;
        }
        err = managejob_outputfontcomment(1, ps_ws);
        if (err) {
            return err;
        }
    }

    /* Output the Epilogue file (if present) - ignore errors. */
    if (err == NULL) {
        (void)pagebox_insertfile(epilogue_filename, core_ws);
    }

    /* And terminate with a CTRL-D if required. */
    if (ps_job_ws->jobusectrld != 0) {
        err = (output_character)(4, ps_ws);
        if (err) {
            return err;
        }
    }

    /* Now free the list of declared fonts. */
    {
        uint32_t node = ps_job_ws->declaredfonts;
        while (node > 0) {
            uint32_t next = *(const uint32_t *)(uintptr_t)node;
            err = XOS_Module(ModHandReason_Free, (void *)(uintptr_t)node, 0, NULL);
            if (err) {
                break;
            }
            node = next;
        }
        if (err) {
            return err;
        }
    }

    /* Make sure output is flushed. */
    err = bput_flush(ps_ws);
    return err;
}

_kernel_oserror *managejob_suspend(CoreJobWorkspace *job_ws,
                                  CoreGlobalWorkspace *core_ws) {
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    return bput_flush(ps_ws);
}

void managejob_resume(CoreJobWorkspace *job_ws,
                      CoreGlobalWorkspace *core_ws) {
    (void)job_ws;
    (void)core_ws;
}

_kernel_oserror *managejob_abort(CoreJobWorkspace *job_ws,
                                CoreGlobalWorkspace *core_ws) {
    (void)core_ws;
    /* Set the output stream to 0 if the job is aborted. */
    int32_t handle = (int32_t)job_ws->jobhandle;
    return XOS_Args(3, handle, 0);
}
