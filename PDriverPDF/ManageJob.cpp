#include "Core/PDriver.h"
#include "ManageJob.h"

#include "PDriverPDF.h"
#include "Private.h"

#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <stddef.h>
#include <string.h>

extern const uint32_t PDriverMiscOp_PS_DF;
extern const uint32_t PDriverMiscOp_PS_DSF;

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

static _kernel_oserror *managejob_outputfontcomment(uint32_t supplied,
                                                   PDriverWS& psWS) {
    _kernel_oserror *err;

    if ((err = output_immstring("%%Document", psWS)) != nullptr)
        return err;
    if (supplied != 0) {
        if ((err = output_immstring("Supplied", psWS)) != nullptr)
            return err;
    }
    if ((err = output_immstring("Fonts: ", psWS)) != nullptr)
        return err;

    uint8_t *enum_buf = (uint8_t *)psWS.globaltempws.fontPlotting.enumeration_buf;
    uint32_t handle_state = 0;
    uint32_t flags_state = 0;
    uint32_t line = 0;

    for (;;) {
        uint32_t size = 12;
        err = XPDriver_MiscOp(2, enum_buf, &size, &handle_state, &flags_state);
        if (err)
            break;
        
        if (size != 0) 
            break;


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

_kernel_oserror *managejob_allocate(const CoreWS* ws,
                                    CoreJobWS*& job_ws_out)
{
    bool colour = !!(ws->globalInfo.features & PDriverInfo::Colour_Colour);

    size_t size = sizeof(JobWS);
    if (colour)
        size += 256 * sizeof(uint32_t);

    void* block;
    _kernel_oserror *err = rma_claim(size, block);
    if (err)
        return err;

    JobWS* ps_job_ws = (JobWS*)block;
    job_ws_out = ps_job_ws;

    if (colour)
        managejob_allocate_inittable(ps_job_ws->getPixelValuesTable());

    return nullptr;
}

_kernel_oserror *managejob_init(int32_t handle,
                               const char *title,
                               CoreJobWS *job_ws,
                               CoreWS& ws) {
    JobWS *ps_job_ws = (JobWS *)job_ws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err;

#if PSDebugManageJ
    err = output_immstring(handle, psWS, "% managejob_init\n");
    if (err) {
        return err;
    }
#endif

    /* PDF output never uses CTRL-D/prologues. */
    ps_job_ws->jobusectrld = 0;
    ps_job_ws->jobverbose = 0;
    ps_job_ws->jobaccents = 0;
    ps_job_ws->joblevel2 = 0;

    /* Current colour is unknown. */
    ps_job_ws->currentcolptr = &ps_job_ws->currentcols[0];
    ps_job_ws->currentcols[0] = 0xFFFFFFFFu;
    ps_job_ws->jobclipped = 0;
    ps_job_ws->jobbaseclip = 0;

    /* Initialise the list of declared fonts to "no list". */
    ps_job_ws->declaredfonts.init();

    /* No PostScript prologue in PDF output. */
    ps_job_ws->sendprologue = 0;

#if PSTextSpeedUps
    /* Current font is unknown. */
    ps_job_ws->currentfontptr = &ps_job_ws->currentfonts[0];
    ps_job_ws->currentfonts[0] = 0xFFFFFFFFu;
#endif

    /* Zero the font mapping table. */
    memset(ps_job_ws->fontmapping, 0, sizeof(ps_job_ws->fontmapping));

    /* VDU5 character cache starts empty. */
    memset(ps_job_ws->vducharsdefined, 0, sizeof(ps_job_ws->vducharsdefined));
    memset(ps_job_ws->vduchardata, 0, sizeof(ps_job_ws->vduchardata));

    /* Initialise bput buffering. */
    psWS.bputNbuff = 0;

    err = pdf_begin_document(*ps_job_ws, psWS, title);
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

_kernel_oserror *managejob_finalise(int32_t handle,
                                   CoreJobWS *job_ws,
                                   CoreWS& ws) {
    JobWS *ps_job_ws = (JobWS *)job_ws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err;

#if PSDebugManageJ
    err = output_immstring(handle, psWS, "% managejob_finalise\n");
    if (err) {
        return err;
    }
#endif

    err = pdf_end_document(*ps_job_ws, psWS);
    if (err) {
        return err;
    }

    /* Now free the list of declared fonts. */
    err = ps_job_ws->declaredfonts.empty();
    if (err)
        return err;
    if (ps_job_ws->pdf_pages) {
        (void)rma_free(ps_job_ws->pdf_pages);
        ps_job_ws->pdf_pages = nullptr;
        ps_job_ws->pdf_pages_cap = 0;
        ps_job_ws->pdf_pages_count = 0;
    }
    if (ps_job_ws->pdf_obj_offsets) {
        (void)rma_free(ps_job_ws->pdf_obj_offsets);
        ps_job_ws->pdf_obj_offsets = nullptr;
        ps_job_ws->pdf_obj_offsets_cap = 0;
    }
    return nullptr;
}

_kernel_oserror *managejob_suspend(CoreJobWS *job_ws,
                                  CoreWS& ws) {
    PDriverWS& psWS = *(PDriverWS *)&ws;
    return bput_flush(psWS);
}

void managejob_resume(CoreJobWS *job_ws,
                      CoreWS& ws) {
    (void)job_ws;
    (void)ws;
}

_kernel_oserror *managejob_abort(CoreJobWS *job_ws,
                                CoreWS& ws) {
    (void)ws;
    /* Set the output stream to 0 if the job is aborted. */
    int32_t handle = (int32_t)job_ws->jobhandle;
    return XOS_Args(3, handle, 0);
}
