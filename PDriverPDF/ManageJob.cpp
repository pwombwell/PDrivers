#include "PDriverPDF/ManageJob.h"

#include <stddef.h>
#include <string.h>

#include "PDriverPDF/PDriverPDF.h"
#include "PDriverPDF/Private.h"
#include "Core/OS.h"

extern const uint32_t PDriverMiscOp_PS_DF;
extern const uint32_t PDriverMiscOp_PS_DSF;
extern const uint32_t ModHandReason_Claim;
extern const uint32_t ModHandReason_Free;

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
                                                   PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err;

    if ((err = output_immstring("%%Document", ps_ws)) != nullptr)
        return err;
    if (supplied != 0) {
        if ((err = output_immstring("Supplied", ps_ws)) != nullptr)
            return err;
    }
    if ((err = output_immstring("Fonts: ", ps_ws)) != nullptr)
        return err;

    uint8_t *enum_buf = (uint8_t *)ps_ws->globaltempws.fontPlotting.enumeration_buf;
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
                                   int32_t handle,
                                   CoreJobWorkspace **job_ws_out) {
    (void)handle;
    const uint32_t colour = core_ws->globalInfo.features & PDriverInfo::Colour_Colour;

    const size_t base_size = offsetof(PDriverPDFJobWorkspace, pixelvalues);
    uint32_t size = (uint32_t)base_size;
    if (colour) {
        size += (uint32_t)(256u * sizeof(uint32_t));
    }

    void *block = NULL;
    _kernel_oserror *err = XOS_Module(ModHandReason_Claim, NULL, size, &block);
    if (err) {
        return err;
    }

    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)block;
    CoreJobWorkspace *job_ws = &ps_job_ws->core;

    if (job_ws_out) {
        *job_ws_out = job_ws;
    }

    if (colour) {
        managejob_allocate_inittable(ps_job_ws->pixelvalues);
    }

    return NULL;
}

_kernel_oserror *managejob_init(int32_t handle,
                               const char *title,
                               CoreJobWorkspace *job_ws,
                               CoreGlobalWorkspace *core_ws) {
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err;

#if PSDebugManageJ
    err = output_immstring(handle, ps_ws, "% managejob_init\n");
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
    ps_job_ws->declaredfonts = 0xFFFFFFFFu;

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
    ps_ws->bputNbuff = 0;

    err = pdf_begin_document(ps_job_ws, ps_ws, title);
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

_kernel_oserror *managejob_finalise(int32_t handle,
                                   CoreJobWorkspace *job_ws,
                                   CoreGlobalWorkspace *core_ws) {
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err;

#if PSDebugManageJ
    err = output_immstring(handle, ps_ws, "% managejob_finalise\n");
    if (err) {
        return err;
    }
#endif

    err = pdf_end_document(ps_job_ws, ps_ws);
    if (err) {
        return err;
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
    if (ps_job_ws->pdf_pages) {
        (void)XOS_Module(ModHandReason_Free, ps_job_ws->pdf_pages, 0, NULL);
        ps_job_ws->pdf_pages = NULL;
        ps_job_ws->pdf_pages_cap = 0;
        ps_job_ws->pdf_pages_count = 0;
    }
    if (ps_job_ws->pdf_obj_offsets) {
        (void)XOS_Module(ModHandReason_Free, ps_job_ws->pdf_obj_offsets, 0, NULL);
        ps_job_ws->pdf_obj_offsets = NULL;
        ps_job_ws->pdf_obj_offsets_cap = 0;
    }
    return NULL;
}

_kernel_oserror *managejob_suspend(CoreJobWorkspace *job_ws,
                                  CoreGlobalWorkspace *core_ws) {
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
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
