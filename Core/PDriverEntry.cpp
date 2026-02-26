#include "Core/PDriverEntry.h"

#include <stddef.h>
#include <string.h>

#include "Core/Colour.h"
#include "Core/Constants.h"
#include "Core/Device.h"
#include "Core/Error.h"
#include "Core/JobManager.h"
#include "Core/MsgCode.h"
#include "Core/PDriver.h"
#include "Core/Sprite.h"
#include "Core/OS.h"
#include "Core/Vdu5.h"
#include "Core/Wrch.h"

/* SWI/system constants. */
extern const uint32_t ModHandReason_Claim;
extern const uint32_t ModHandReason_Free;

/* Error blocks from assembler. */
extern const _kernel_oserror ErrorBlock_PrintNoSuchJob;
extern const _kernel_oserror ErrorBlock_PrintPrintingPage;
extern const _kernel_oserror ErrorBlock_PrintNotOnePage;
extern const _kernel_oserror ErrorBlock_PrintNoJobSelected;
extern const _kernel_oserror ErrorBlock_PrintInvalidCopies;
extern const _kernel_oserror ErrorBlock_PrintNoCurrentPage;
extern const _kernel_oserror ErrorBlock_PrintCancelled;
extern const _kernel_oserror ErrorBlock_PrintBadMiscOp;
extern const _kernel_oserror ErrorBlock_PrintNoDuplicates;

/* Intercept helpers from assembler. */
extern _kernel_oserror *adjustintercept(CoreGlobalWorkspace *core_ws);

static const char kBlankDescriptionToken[] = "none";

static uint8_t lowercase_ascii(uint8_t ch) {
    if (ch >= 'A' && ch <= 'Z') {
        return (uint8_t)(ch + ('a' - 'A'));
    }
    return ch;
}

/* Count a control-terminated string, including the terminator byte. */
static uint32_t count_control_terminated(const char *text) {
    if (!text) {
        return 0;
    }
    uint32_t len = 0;
    for (;;) {
        uint8_t ch = (uint8_t)text[len++];
        if (ch < 32u) {
            break;
        }
    }
    return len;
}

/* Copy a control-terminated string, converting terminator to NUL. */
static void copy_control_terminated(char *dst, const char *src) {
    if (!dst || !src) {
        return;
    }
    for (;;) {
        uint8_t ch = (uint8_t)*src++;
        if (ch < 32u) {
            *dst++ = '\0';
            break;
        }
        *dst++ = (char)ch;
    }
}

/* Case-insensitive compare of control-terminated strings. */
static int compare_control_terminated(const char *lhs, const char *rhs) {
    if (!lhs || !rhs) {
        return -1;
    }
    for (;;) {
        uint8_t c0 = lowercase_ascii((uint8_t)*lhs++);
        uint8_t c1 = lowercase_ascii((uint8_t)*rhs++);
        if (c0 < 32u) {
            c0 = 0;
        }
        if (c1 < 32u) {
            c1 = 0;
        }
        if (c0 != c1) {
            return -1;
        }
        if (c0 == 0) {
            return 0;
        }
    }
}

static void defaultdotpattern(CoreJobWorkspace *core_job_ws) {
    memset(core_job_ws->dottedpattern, 0xAA, sizeof(core_job_ws->dottedpattern));
    core_job_ws->dottedlength = 8;
}

static void setscreenparams(uint32_t *params) {
    if (!params) {
        return;
    }
    params[0] = 0x200u + SpriteReason_SwitchOutputToSprite;
    params[1] = 0;
    params[2] = 0;
    params[3] = 1;
}

static _kernel_oserror *selectjob_copyfontlist(CoreGlobalWorkspace *core_ws,
                                              CoreJobWorkspace *job_ws) {
    CoreFontBlockHeader *src = core_ws->fontlist;
    CoreFontBlockHeader *new_head = NULL;

    while (src) {
        uint32_t size = src->fontblock_size;
        void *block = NULL;
        _kernel_oserror *err = XOS_Module(ModHandReason_Claim, NULL, size, &block);
        if (err) {
            return err;
        }

        CoreFontBlockHeader *dst = (CoreFontBlockHeader *)block;
        uint32_t alien_offset = (uint32_t)((uintptr_t)src->fontblock_alienname -
                                           (uintptr_t)src);

        dst->fontblock_next = new_head;
        dst->fontblock_size = size;
        dst->fontblock_flags = src->fontblock_flags;
        dst->fontblock_alienname = (uint32_t)(uintptr_t)((uint8_t *)dst + alien_offset);

        uint32_t data_len = size - fontblock_SIZE;
        memcpy((uint8_t *)dst + fontblock_SIZE,
               (const uint8_t *)src + fontblock_SIZE,
               data_len);

        new_head = dst;
        src = src->fontblock_next;
    }

    job_ws->jobfontlist = new_head;
    return NULL;
}

static _kernel_oserror *miscop_removefontsR2(CoreFontBlockHeader **list_ptr) {
    if (!list_ptr) {
        return NULL;
    }
    CoreFontBlockHeader *block = *list_ptr;
    while (block) {
        CoreFontBlockHeader *next = block->fontblock_next;
        _kernel_oserror *err = XOS_Module(ModHandReason_Free, block, 0, NULL);
        if (err) {
            return err;
        }
        block = next;
    }
    *list_ptr = NULL;
    return NULL;
}

static _kernel_oserror *miscop_addfont(CoreGlobalWorkspace *core_ws,
                                      const char *riscos_name,
                                      const char *alien_name,
                                      uint32_t flags,
                                      uint32_t add_flags) {
    CoreFontBlockHeader **list_ptr = NULL;
    if (core_ws->currenthandle != 0u) {
        list_ptr = &core_ws->currentws->jobfontlist;
    } else {
        list_ptr = &core_ws->fontlist;
    }

    CoreFontBlockHeader **link = list_ptr;
    CoreFontBlockHeader *block = *list_ptr;

    while (block) {
        const char *existing = (const char *)((const uint8_t *)block + fontblock_SIZE);
        if (compare_control_terminated(existing, riscos_name) == 0) {
            if ((add_flags & 1u) != 0u) {
                CoreFontBlockHeader *next = block->fontblock_next;
                _kernel_oserror *err = XOS_Module(ModHandReason_Free, block, 0, NULL);
                if (err) {
                    return err;
                }
                *link = next;
                block = NULL;
                break;
            }
            return LookupSingle(core_ws, &ErrorBlock_PrintNoDuplicates);
        }
        link = &block->fontblock_next;
        block = block->fontblock_next;
    }

    uint32_t riscos_len = count_control_terminated(riscos_name);
    uint32_t alien_len = count_control_terminated(alien_name);
    uint32_t total = fontblock_SIZE + riscos_len + alien_len;
    total = (total + 3u) & ~3u;

    void *new_block = NULL;
    _kernel_oserror *err = XOS_Module(ModHandReason_Claim, NULL, total, &new_block);
    if (err) {
        return err;
    }

    CoreFontBlockHeader *header = (CoreFontBlockHeader *)new_block;
    header->fontblock_next = *list_ptr;
    *list_ptr = header;

    header->fontblock_size = total;
    header->fontblock_flags = flags;

    uint8_t *name_start = (uint8_t *)header + fontblock_SIZE;
    copy_control_terminated((char *)name_start, riscos_name);

    uint8_t *alien_start = (uint8_t *)header + fontblock_SIZE + riscos_len;
    header->fontblock_alienname = (uint32_t)(uintptr_t)alien_start;
    copy_control_terminated((char *)alien_start, alien_name);

    return NULL;
}

static _kernel_oserror *miscop_enumfonts(CoreGlobalWorkspace *core_ws,
                                        _kernel_swi_regs *regs) {
    CoreFontBlockHeader *list = NULL;
    if (core_ws->currenthandle != 0u) {
        list = core_ws->currentws->jobfontlist;
    } else {
        list = core_ws->fontlist;
    }

    uint32_t handle = regs->r[3];
    CoreFontBlockHeader *block = list;
    uint32_t skip = handle;

    while (skip > 0u && block) {
        block = block->fontblock_next;
        skip--;
    }
    if (skip > 0u) {
        return NULL;
    }
    if (!block) {
        regs->r[3] = 0;
        return NULL;
    }

    uint8_t *buffer = (uint8_t *)(uintptr_t)regs->r[1];
    uint32_t size = regs->r[2];

    if (!buffer) {
        while (block) {
            size += 12u;
            handle += 1u;
            block = block->fontblock_next;
        }
        regs->r[2] = size;
        regs->r[3] = 0;
        return NULL;
    }

    while (block && size >= 12u) {
        uint32_t riscos_ptr = (uint32_t)(uintptr_t)((uint8_t *)block +
                                                    fontblock_SIZE);
        uint32_t alien_ptr = block->fontblock_alienname;
        uint32_t flags = block->fontblock_flags;

        ((uint32_t *)(void *)buffer)[0] = riscos_ptr;
        ((uint32_t *)(void *)buffer)[1] = alien_ptr;
        ((uint32_t *)(void *)buffer)[2] = flags;

        buffer += 12u;
        size -= 12u;
        handle += 1u;
        block = block->fontblock_next;
    }

    regs->r[1] = (uint32_t)(uintptr_t)buffer;
    regs->r[2] = size;
    regs->r[3] = block ? handle : 0;
    return NULL;
}

static _kernel_oserror *getrectangle_shared(CoreGlobalWorkspace *core_ws,
                                           CoreJobWorkspace *core_job_ws,
                                           _kernel_swi_regs *regs,
                                           _kernel_oserror *err) {
    int32_t copies = (int32_t)regs->r[0];
    uint32_t rect_id = 0;
    int32_t left = 0;
    int32_t bottom = 0;
    int32_t right = 0;
    int32_t top = 0;

    if (!err) {
        err = pagebox_nextbox(copies,
                              &copies,
                              &rect_id,
                              &left,
                              &bottom,
                              &right,
                              &top,
                              core_ws);
    }

    _kernel_oserror *escape_err = disableandcheckescapes(core_ws);
    if (!err && escape_err) {
        err = escape_err;
    }
    if (err)
        return makepersistenterror(core_ws, err);

    if (copies == 0) {
        _kernel_oserror *clear_err = clearrectangles(core_job_ws);
        if (clear_err) {
            clear_err = makepersistenterror(core_ws, clear_err);
            regs->r[0] = (uint32_t)(uintptr_t)clear_err;
            return clear_err;
        }
        core_job_ws->disabled = (uint8_t)disabled_nopage;
        core_job_ws->copiestodo = 0;
        regs->r[0] = 0;
        return NULL;
    }

    if (core_ws->counting_pass != 0u) {
        int32_t *out = (int32_t *)(uintptr_t)regs->r[1];
        if (out) {
            out[0] = left;
            out[1] = bottom;
            out[2] = right;
            out[3] = top;
        }
        core_job_ws->disabled = 0;
        core_job_ws->copiestodo = (uint32_t)copies;
        regs->r[0] = ((uint32_t)copies) | (1u << 24);
        regs->r[2] = rect_id;
        return NULL;
    }

    int32_t off_x = core_job_ws->usersoffset[0];
    int32_t off_y = core_job_ws->usersoffset[1];
    left += off_x;
    bottom += off_y;
    right += off_x;
    top += off_y;

    int32_t *out = (int32_t *)(uintptr_t)regs->r[1];
    if (out) {
        out[0] = left;
        out[1] = bottom;
        out[2] = right;
        out[3] = top;
    }

    err = wrch_defaultbox(core_ws);
    if (!err) {
        defaultdotpattern(core_job_ws);
    }
    if (!err) {
        core_job_ws->currentsprite[0] = -1;
    }
    if (!err) {
        err = pagebox_cleartobg(core_ws);
    }
    if (!err) {
        core_job_ws->bgmode = 0;
        uint32_t gcol = (uint32_t)core_job_ws->bggcol;
        gcol = (gcol & 0x00FFFFFFu) | 0x80000000u;
        core_job_ws->bggcol = (int32_t)gcol;
        core_job_ws->bgrgb = (int32_t)core_job_ws->usersbg;
    }
    if (!err) {
        err = initvdu5info(core_ws);
    }

    if (err) {
        return makepersistenterror(core_ws, err);
    }

    core_job_ws->disabled = 0;
    core_job_ws->copiestodo = (uint32_t)copies;
    regs->r[0] = (uint32_t)copies;
    regs->r[2] = rect_id;
    return NULL;
}

static _kernel_oserror *selectjob_common(_kernel_swi_regs *regs,
                                        CoreGlobalWorkspace *core_ws,
                                        uint8_t illustration) {
    uint32_t new_handle = regs->r[0];
    uint32_t old_handle = core_ws->currenthandle;
    CoreJobWorkspace *old_ws = core_ws->currentws;
    CoreJobWorkspace *job_ws = NULL;
    CoreJobWorkspace **link_ptr = NULL;
    CoreJobWorkspace *new_job = NULL;
    size_t i = 0;
    uint32_t r0 = 0;
    uint32_t r1 = 0;
    uint32_t r2 = 0;
    uint32_t r3 = 0;

    if (new_handle == old_handle) {
        return NULL;
    }

    _kernel_oserror *err = NULL;

    if (old_handle != 0u) {
        err = managejob_suspend(old_ws, core_ws);
#if DevelopmentChecks
        if (err) {
            (void)adjustintercept(core_ws);

            return err;
        }
#endif
    }

    if (new_handle == 0u) {
        core_ws->currenthandle = 0;
        core_ws->currentws = (CoreJobWorkspace *)BadPtr;

        err = adjustintercept(core_ws);

        if (!err)
            regs->r[0] = old_handle;

        return err;
    }

    if (findjob(core_ws, new_handle, &job_ws, &link_ptr)) {
        core_ws->currenthandle = new_handle;
        core_ws->currentws = job_ws;
        managejob_resume(job_ws, core_ws);

        err = adjustintercept(core_ws);

        if (!err)
            regs->r[0] = old_handle;

        return err;
    }

    err = managejob_allocate(core_ws, &new_job);
    if (err)
        goto selectjob_previousjob;

    new_job->jobhandle = new_handle;
    new_job->joblink = core_ws->printjoblist;
    new_job->copiestodo = 0;
    new_job->rectlist = NULL;
    core_ws->printjoblist = new_job;

    new_job->jobfontlist = NULL;
    new_job->illustrationjob = illustration;

    core_ws->currenthandle = new_handle;
    core_ws->currentws = new_job;

    new_job->info_xpixelres = core_ws->info_globalxpixelres;
    new_job->info_ypixelres = core_ws->info_globalypixelres;
    new_job->info_features = core_ws->info_globalfeatures;
    new_job->info_nameat = NULL;
    new_job->info_xhtoneres = core_ws->info_globalxhtoneres;
    new_job->info_yhtoneres = core_ws->info_globalyhtoneres;
    new_job->info_printer = core_ws->info_globalprinter;

    if (core_ws->info_globalprintername != NULL) {
        void *name_block_raw = NULL;
        err = XOS_Module(ModHandReason_Claim, NULL,
                         core_ws->info_globalnamelength, &name_block_raw);
        if (err)
            goto selectjob_deallocateandpreviousjob;

        {
            char *name_block = (char *)name_block_raw;
        new_job->info_printer = name_block;
        new_job->info_nameat = name_block;
        strcpy(name_block, core_ws->info_globalprintername);
        }
    }

    new_job->size_width = core_ws->size_globalwidth;
    new_job->size_height = core_ws->size_globalheight;
    new_job->size_leftX = core_ws->size_globalleftX;
    new_job->size_bottomY = core_ws->size_globalbottomY;
    new_job->size_rightX = core_ws->size_globalrightX;
    new_job->size_topY = core_ws->size_globaltopY;

    new_job->persistenterror = 0;
    new_job->wrchqueuepos = 0;
    new_job->textbufferpos = 0;
#if DoFontSpriteVdu
    new_job->doingfontplot = 0;
#endif

    setscreenparams(new_job->jobspriteparams);

    err = readcurvduvariables(new_job);
    if (!err) {
        err = initvdu5info(core_ws);
    }
    if (err) {
        goto selectjob_deallocateandpreviousjob;
    }

    for (i = 0; i < (sizeof(new_job->fontpalette) / sizeof(new_job->fontpalette[0])); ++i) {
        new_job->fontpalette[i] = -1;
    }

    err = XFont_CurrentFont(r0, r1, r2, r3);
    if (!err) {
        err = font_fg(r1, core_ws);
    }
    if (!err) {
        err = font_bg(r2, core_ws);
    }
    if (!err) {
        new_job->fontcoloffset = (int32_t)r3;
        err = font_coloffset((int32_t)r3, core_ws);
    }
    if (err) {
        goto selectjob_deallocateandpreviousjob;
    }

    new_job->disabled = (uint8_t)disabled_nopage;
    new_job->numberofpages = 0;

    {
        _kernel_oserror *escape_err = enableescapes(core_ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }
    if (!err) {
        err = managejob_init((const char *)(uintptr_t)regs->r[1],
                             new_job,
                             core_ws);
    }
    if (!err) {
        err = selectjob_copyfontlist(core_ws, new_job);
    }
    {
        _kernel_oserror *escape_err = disableandcheckescapes(core_ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }
    if (err)
        goto selectjob_deallocateandpreviousjob;

    err = adjustintercept(core_ws);
    if (!err)
        regs->r[0] = old_handle;

    return err;

selectjob_deallocateandpreviousjob:
    if (new_job) {
        (void)deletejob(core_ws, new_job, &core_ws->printjoblist);
    }

selectjob_previousjob:
    core_ws->currenthandle = old_handle;
    if (old_handle == 0u) {
        core_ws->currentws = (CoreJobWorkspace *)(uintptr_t)BadPtr;
    } else {
        core_ws->currentws = old_ws;
        managejob_resume(old_ws, core_ws);
    }

    err = adjustintercept(core_ws);

    if (!err)
        regs->r[0] = old_handle;

    return err;
}

// ----------------------------------------------------------------------------
//
//  SWI PDriver_Info implementation
//
//    Entry: -
//
//    Exit:  R0 (top 16 bits) identifies general type of printer driven.
//           R0 (bottom 16 bits) = 100 * version number of printer driver.
//           R1 = X pixel resolution of printer driven (pixels/inch).
//           R2 = Y pixel resolution of printer driven (pixels/inch).
//           R3 = features word:
//                Bit 0 set => colour
//                If bit 0 set, bit 1 set => full colour range not available.
//                Bit 2 set => only a discrete set of colours supported.
//                Bit 8 set => cannot handle filled shapes well.
//                Bit 9 set => cannot handle thick lines well.
//                Bit 10 set => cannot handle overwriting well.
//                Bit 11 set => can handle transformed sprite plotting.
//                Bit 12 set => can handle new Font Manager features (transforms, encodings etc..).
//                Bit 13 set => can handle new DrawPage features (flag byte in R0)
//                Bit 24 set => supports the PDriver_ScreenDump call.
//                Bit 25 set => supports arbitrary transformations (else only
//                              axis-preserving ones).
//                Bit 26 set => supports the PDriver_InsertIllustration call.
//                Bit 27 set => supports the PDriver_MiscOp call.
//                Bit 28 set => supports the PDriver_SetDevice call.
//                Bit 29 set => supports the PDriver_DeclareFont call.
//
//           R4 -> adjectival description of printers supported (a maximum of
//                20 characters ???, excluding the zero-termination).
//           R5 = X halftone resolution (repeats/inch). If no halftoning is
//                done, this is equal to the value returned in R1.
//           R6 = Y halftone resolution (repeats/inch). If no halftoning is
//                done, this is equal to the value returned in R2.
//           R7 identifies a specific configured printer and is zero unless it
//              has been changed via PDriver_SetInfo.
//
//  Some of these values can be changed by the PDriver_SetInfo call. If
//  PDriver_Info is called while a print job is selected, the values returned
//  are those that were in effect when that print job was started (i.e. when
//  it was first selected using PDriver_SelectJob). If PDriver_Info is called
//  when no print job is active, the values returned are the current ones.
//
//  Initially, these values should be correct for some standard printer within
//  the class of printers supported by the printer driver.
//
// ----------------------------------------------------------------------------
_kernel_oserror *PDriver_Info_Handler(int number, _kernel_swi_regs *regs, void *pw)
{
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;

    const CoreJobWorkspace *job_ws =
        (core_ws->currenthandle != 0u) ? core_ws->currentws : NULL;

    // If no print job active, use global values, else local
    if (!job_ws) {
        regs->r[1] = core_ws->info_globalxpixelres;
        regs->r[2] = core_ws->info_globalypixelres;
        regs->r[3] = core_ws->info_globalfeatures;
        regs->r[4] = (uint32_t)core_ws->info_globalprintername;
        regs->r[5] = core_ws->info_globalxhtoneres;
        regs->r[6] = core_ws->info_globalyhtoneres;
        regs->r[7] = (uint32_t)core_ws->info_globalprinter;
    } else {
        regs->r[1] = job_ws->info_xpixelres;
        regs->r[2] = job_ws->info_ypixelres;
        regs->r[3] = job_ws->info_features;
        regs->r[4] = (uint32_t)job_ws->info_nameat;
        regs->r[5] = job_ws->info_xhtoneres;
        regs->r[6] = job_ws->info_yhtoneres;
        regs->r[7] = (uint32_t)job_ws->info_printer;
    }

    if (regs->r[4] == 0) {
        const char *token = NULL;
        uint32_t length = 0;
        _kernel_oserror *err = LookupToken(core_ws,
                                          kBlankDescriptionToken,
                                          &token,
                                          &length);
        if (err)
            return err;

        core_ws->info_globalnamelength = length;
        {
            void *block = NULL;
            err = XOS_Module(ModHandReason_Claim, NULL, length, &block);
            if (err) {
                return err;
            }

            core_ws->info_globalprintername = (char *)block;
            copy_control_terminated((char *)block, token);
            regs->r[4] = (uint32_t)(uintptr_t)core_ws->info_globalprintername;
        }
    }

    regs->r[0] = ((uint32_t)PrinterNumber << 16) + (uint32_t)VersionNumber;
    return NULL;
}

// ----------------------------------------------------------------------------
//
//  SWI PDriver_SetInfo implementation
//
//    Entry: R1 = X pixel resolution of printer driven (pixels/inch).
//           R2 = Y pixel resolution of printer driven (pixels/inch).
//           R3 (bit 0) is zero to set monochrome, 1 to set colour. The other
//                bits of R3 are currently ignored.
//           R4 = pointer to printer name
//           R5 = X halftone resolution (repeats/inch). If no halftoning is
//                to be done, this should be equal to the value in R1.
//           R6 = Y halftone resolution (repeats/inch). If no halftoning is
//                to be done, this should be equal to the value in R2.
//           R7 identifies a specific configured printer.
//
//    Exit:  -
//
//  This call should be used to reconfigure the printer driver for a specific
//  printer within the general class of printers it supports (e.g. an Apple
//  LaserWriter within the class of PostScript printers). Note that it only
//  affects print jobs started after it is called - existing print jobs use
//  whatever values were in effect when they were started.
//
// ----------------------------------------------------------------------------
_kernel_oserror *PDriver_SetInfo_Handler(int number, _kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;
    _kernel_oserror *err;

    if ((err = configure_vetinfo(regs)) != NULL)
        return err;

    const char* r4 = (const char *)regs->r[4];
    uint32_t r7 = regs->r[7];

    // Only allow colour/monochrome bit modification
    uint32_t diff = core_ws->info_globalfeatures ^ regs->r[3];
    diff &= ~1u;
    core_ws->info_globalfeatures ^= diff;

    core_ws->info_globalxpixelres = regs->r[1];
    core_ws->info_globalypixelres = regs->r[2];
    core_ws->info_globalxhtoneres = regs->r[5];
    core_ws->info_globalyhtoneres = regs->r[6];
    core_ws->info_globalprinter = (void *)regs->r[7];

    if (core_ws->info_globalprintername) {
        free(core_ws->info_globalprintername);
        core_ws->info_globalprintername = NULL;
    }

    if (r4 == 0)
        return NULL;

    uint32_t name_len = count_control_terminated(r4);
    core_ws->info_globalnamelength = (name_len + 3u) & ~3u; // word align size

    {
        uint32_t alloc_len = core_ws->info_globalnamelength;
        void *block;
        if ((err = rma_alloc(alloc_len, &block)) != nullptr)
            return err;

        core_ws->info_globalprintername = (char *)block;
    }
    if (core_ws->info_globalprintername != NULL) {
        memcpy(core_ws->info_globalprintername, r4, name_len);
        if (name_len != 0u) {
            core_ws->info_globalprintername[name_len - 1u] = '\0';
        }
    }

    return NULL;
}

_kernel_oserror *PDriver_CheckFeatures(_kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;

    uint32_t mask = regs->r[0];
    uint32_t value = regs->r[1];
    uint32_t features = (core_ws->currenthandle == 0u)
        ? core_ws->info_globalfeatures
        : core_ws->currentws->info_features;

    if ((features & mask) != (value & mask))
        return configure_makeerror(mask, value, features, core_ws);

    return NULL;
}

_kernel_oserror *PDriver_PageSize(_kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;

    const CoreJobWorkspace *job_ws =
        (core_ws->currenthandle != 0u) ? core_ws->currentws : NULL;

    regs->r[1] = job_ws ? job_ws->size_width : core_ws->size_globalwidth;
    regs->r[2] = job_ws ? job_ws->size_height : core_ws->size_globalheight;
    regs->r[3] = job_ws ? job_ws->size_leftX : core_ws->size_globalleftX;
    regs->r[4] = job_ws ? job_ws->size_bottomY : core_ws->size_globalbottomY;
    regs->r[5] = job_ws ? job_ws->size_rightX : core_ws->size_globalrightX;
    regs->r[6] = job_ws ? job_ws->size_topY : core_ws->size_globaltopY;
    return NULL;
}

_kernel_oserror *PDriver_SetPageSize(_kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;

    core_ws->size_globalwidth = regs->r[1];
    core_ws->size_globalheight = regs->r[2];
    core_ws->size_globalleftX = regs->r[3];
    core_ws->size_globalbottomY = regs->r[4];
    core_ws->size_globalrightX = regs->r[5];
    core_ws->size_globaltopY = regs->r[6];
    return NULL;
}

_kernel_oserror *PDriver_SelectIllustration(_kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;

    return selectjob_common(regs, core_ws, 1);
}

_kernel_oserror *PDriver_SelectJob(_kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;

    return selectjob_common(regs, core_ws, 0);
}

_kernel_oserror *PDriver_CurrentJob(_kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;

    regs->r[0] = core_ws->currenthandle;
    return NULL;
}

_kernel_oserror *PDriver_EndJob(_kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;

    uint32_t handle = regs->r[0];
    CoreJobWorkspace *job_ws = NULL;
    CoreJobWorkspace **link_ptr = NULL;
    _kernel_oserror *err = NULL;

    if (!findjob(core_ws, handle, &job_ws, &link_ptr)) {
        err = LookupSingle(core_ws, &ErrorBlock_PrintNoSuchJob);
        (void)adjustintercept(core_ws);

        return err;
    }

    CoreJobWorkspace *saved_ws = core_ws->currentws;
    core_ws->currentws = job_ws;
    err = checkpersistenterror(core_ws);
    core_ws->currentws = saved_ws;
    if (err)
        return err;

    if (job_ws->illustrationjob != 0u && job_ws->numberofpages != 1u) {
        err = LookupSingle(core_ws, &ErrorBlock_PrintNotOnePage);
    }
    if (!err && job_ws->copiestodo != 0u) {
        err = LookupSingle(core_ws, &ErrorBlock_PrintPrintingPage);
    }

    {
        _kernel_oserror *escape_err = enableescapes(core_ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }
    if (!err) {
        err = managejob_finalise(job_ws, core_ws);
    }
    {
        _kernel_oserror *escape_err = disableandcheckescapes(core_ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }
    if (!err) {
        err = deletejob(core_ws, job_ws, link_ptr);
    }

    if (err) {
        core_ws->currentws = job_ws;
        err = makepersistenterror(core_ws, err);
        core_ws->currentws = saved_ws;

        return err;
    }

    if (core_ws->currenthandle == handle) {
        core_ws->currenthandle = 0;
        core_ws->currentws = (CoreJobWorkspace *)(uintptr_t)BadPtr;
        err = adjustintercept(core_ws);
        if (err)
            return err;

    }

    return NULL;
}

_kernel_oserror *PDriver_AbortJob(_kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;

    uint32_t handle = regs->r[0];
    CoreJobWorkspace *job_ws = NULL;
    CoreJobWorkspace **link_ptr = NULL;
    _kernel_oserror *err = NULL;

    if (!findjob(core_ws, handle, &job_ws, &link_ptr))
        return LookupSingle(core_ws, &ErrorBlock_PrintNoSuchJob);

    _kernel_oserror *abort_err = managejob_abort(job_ws, core_ws);
    _kernel_oserror *del_err = deletejob(core_ws, job_ws, link_ptr);
    if (!err && abort_err) {
        err = abort_err;
    }
    if (!err && del_err) {
        err = del_err;
    }

    if (!err) {
        core_ws->counting_pass = 0;
        if (core_ws->currenthandle == handle) {
            core_ws->currenthandle = 0;
            core_ws->currentws = (CoreJobWorkspace *)(uintptr_t)BadPtr;
        }
    }

    _kernel_oserror *adj_err = adjustintercept(core_ws);
    if (!err && adj_err) {
        err = adj_err;
    }

    return err;
}

_kernel_oserror *PDriver_Reset(_kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;

    _kernel_oserror *err = NULL;
    while (core_ws->printjoblist && !err) {
        CoreJobWorkspace *job_ws = core_ws->printjoblist;
        _kernel_oserror *abort_err = managejob_abort(job_ws, core_ws);
        _kernel_oserror *del_err = deletejob(core_ws, job_ws, &core_ws->printjoblist);
        if (!err && abort_err) {
            err = abort_err;
        }
        if (!err && del_err) {
            err = del_err;
        }
    }

    core_ws->currenthandle = 0;
    core_ws->currentws = (CoreJobWorkspace *)(uintptr_t)BadPtr;

    _kernel_oserror *adj_err = adjustintercept(core_ws);
    if (!err && adj_err) {
        err = adj_err;
    }

    if (!err) {
        err = miscop_removefontsR2(&core_ws->fontlist);
    }

    return err;
}

_kernel_oserror *PDriver_GiveRectangle(_kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;
    _kernel_oserror *err = NULL;

    if (core_ws->currenthandle == 0u)
        return LookupSingle(core_ws, &ErrorBlock_PrintNoJobSelected);

    CoreJobWorkspace *job_ws = core_ws->currentws;
    err = checkpersistenterror(core_ws);
    if (err)
        return err;

    if (job_ws->copiestodo != 0u) {
        err = LookupSingle(core_ws, &ErrorBlock_PrintPrintingPage);
        err = makepersistenterror(core_ws, err);
        return err;
    }

    void *block = NULL;
    err = XOS_Module(ModHandReason_Claim,
                     NULL,
                     (uint32_t)sizeof(CoreUserRectangle),
                     &block);
    if (err)
        return makepersistenterror(core_ws, err);

    CoreUserRectangle *rect = (CoreUserRectangle *)block;
    rect->nextrectangle = NULL;

    CoreUserRectangle **link = &job_ws->rectlist;
    while (*link) {
        link = &(*link)->nextrectangle;
    }
    *link = rect;

    rect->rectangleid = regs->r[0];
    rect->rectanglebg = regs->r[4];

    const int32_t *box = (const int32_t *)(uintptr_t)regs->r[1];
    int32_t left = box[0];
    int32_t bottom = box[1];
    int32_t right = box[2];
    int32_t top = box[3];

    rect->rectoffset[0] = left;
    rect->rectoffset[1] = bottom;
    rect->rectbox[0] = right - left;
    rect->rectbox[1] = top - bottom;

    const int32_t *transform = (const int32_t *)(uintptr_t)regs->r[2];
    memcpy(rect->recttransform, transform, sizeof(rect->recttransform));

    const int32_t *bottomleft = (const int32_t *)(uintptr_t)regs->r[3];
    rect->rectbottomleft[0] = bottomleft[0];
    rect->rectbottomleft[1] = bottomleft[1];

    return NULL;
}

_kernel_oserror *PDriver_DrawPage(_kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;

    if (core_ws->currenthandle == 0u)
        return LookupSingle(core_ws, &ErrorBlock_PrintNoJobSelected);

    CoreJobWorkspace *job_ws = core_ws->currentws;
    _kernel_oserror *err = checkpersistenterror(core_ws);
    if (err)
        return err;

    if (job_ws->copiestodo != 0u) {
        err = LookupSingle(core_ws, &ErrorBlock_PrintPrintingPage);
    }

    if (!err && (regs->r[0] & 0xFE000000u) != 0u) {
        err = LookupSingle(core_ws, &ErrorBlock_PrintInvalidCopies);
    }

    if (!err) {
        uint32_t flags = regs->r[0] & 0xFF000000u;
        regs->r[0] -= flags;
        core_ws->counting_pass = (flags & 0x01000000u) ? 1u : 0u;
    }

    if (!err) {
        uint32_t pages = job_ws->numberofpages + 1u;
        job_ws->numberofpages = pages;
        if (pages != 1u && job_ws->illustrationjob != 0u) {
            err = LookupSingle(core_ws, &ErrorBlock_PrintNotOnePage);
        }
    }

    {
        _kernel_oserror *escape_err = enableescapes(core_ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }

    if (!err) {
        err = pagebox_setup((int32_t)regs->r[0],
                            (int32_t)regs->r[2],
                            (const char *)(uintptr_t)regs->r[3],
                            core_ws);
    }

    return getrectangle_shared(core_ws, job_ws, regs, err);
}

_kernel_oserror *PDriver_GetRectangle(_kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;

    if (core_ws->currenthandle == 0u)
        return LookupSingle(core_ws, &ErrorBlock_PrintNoJobSelected);

    CoreJobWorkspace *job_ws = core_ws->currentws;
    _kernel_oserror *err = checkpersistenterror(core_ws);
    if (err)
        return err;

    if (job_ws->copiestodo == 0u) {
        err = LookupSingle(core_ws, &ErrorBlock_PrintNoCurrentPage);
    }

    if (!err) {
        err = vdu5_flush(core_ws);
    }

    {
        _kernel_oserror *escape_err = enableescapes(core_ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }

    if (!err) {
        regs->r[0] = job_ws->copiestodo;
    }
    return getrectangle_shared(core_ws, job_ws, regs, err);
}

_kernel_oserror *PDriver_CancelJob(_kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;

    uint32_t handle = regs->r[0];
    CoreJobWorkspace *job_ws = NULL;
    CoreJobWorkspace **link_ptr = NULL;

    if (!findjob(core_ws, handle, &job_ws, &link_ptr)) {
        return LookupSingle(core_ws, &ErrorBlock_PrintNoSuchJob);
    }

    _kernel_oserror *err = LookupSingle(core_ws, &ErrorBlock_PrintCancelled);
    CoreJobWorkspace *saved_ws = core_ws->currentws;
    core_ws->currentws = job_ws;
    (void)makepersistentnosuffix(core_ws, err);
    core_ws->currentws = saved_ws;

    return NULL;
}

_kernel_oserror *PDriver_EnumerateJobs(_kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;

    uint32_t prev = regs->r[0];
    CoreJobWorkspace *job_ws = NULL;
    CoreJobWorkspace **link_ptr = NULL;

    if (prev == 0u) {
        job_ws = core_ws->printjoblist;
    } else if (!findjob(core_ws, prev, &job_ws, &link_ptr)) {
        return LookupSingle(core_ws, &ErrorBlock_PrintNoSuchJob);
    } else {
        job_ws = job_ws ? job_ws->joblink : NULL;
    }

    regs->r[0] = job_ws ? job_ws->jobhandle : 0u;
    return NULL;
}

_kernel_oserror *PDriver_CancelJobWithError(_kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;

    uint32_t handle = regs->r[0];
    CoreJobWorkspace *job_ws = NULL;
    CoreJobWorkspace **link_ptr = NULL;

    if (!findjob(core_ws, handle, &job_ws, &link_ptr)) {
        return LookupSingle(core_ws, &ErrorBlock_PrintNoSuchJob);
    }

    _kernel_oserror *err = (_kernel_oserror *)(uintptr_t)regs->r[1];
    CoreJobWorkspace *saved_ws = core_ws->currentws;
    core_ws->currentws = job_ws;
    (void)makepersistentnosuffix(core_ws, err);
    core_ws->currentws = saved_ws;
    return NULL;
}

_kernel_oserror *PDriver_DeclareFont(_kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;

    if (core_ws->currenthandle == 0u) {
        return LookupSingle(core_ws, &ErrorBlock_PrintNoJobSelected);
    }

    CoreJobWorkspace *job_ws = core_ws->currentws;
    _kernel_oserror *err = checkpersistenterror(core_ws);
    if (err)
        return err;

    if (job_ws->copiestodo != 0u)
        return LookupSingle(core_ws, &ErrorBlock_PrintNoCurrentPage);

    uint32_t handle = regs->r[0];
    uint32_t flags = regs->r[2];

    const char *name_ptr = (const char *)(uintptr_t)regs->r[1];

    void *temp_block = NULL;

    if (handle != 0u) {
        uint32_t size_bytes = 0;
        err = XFont_ReadDefnSize((int32_t)handle, 0x4C4C5546u, &size_bytes);
        if (err)
            return err;

        size_bytes = (size_bytes + 3u) & ~3u;
        err = XOS_Module(ModHandReason_Claim, NULL, size_bytes, &temp_block);
        if (err)
            return err;

        int32_t size_x = 0;
        int32_t size_y = 0;
        err = XFont_ReadDefn((int32_t)handle,
                             (char *)temp_block,
                             0x4C4C5546u,
                             &size_x,
                             &size_y);
        if (err) {
            (void)XOS_Module(ModHandReason_Free, temp_block, 0, NULL);
            return err;
        }
        name_ptr = (const char *)temp_block;
    }

    err = font_declare(name_ptr, flags, core_ws);
    if (temp_block) {
        (void)XOS_Module(ModHandReason_Free, temp_block, 0, NULL);
    }

    return err;
}

_kernel_oserror *PDriver_MiscOp(_kernel_swi_regs *regs, void *pw) {
    CoreGlobalWorkspace *core_ws = (CoreGlobalWorkspace *)pw;

    uint32_t reason = regs->r[0];
    if ((reason & TopBit) != 0u) {
        return miscop_decode(reason, core_ws, regs);
    }

    _kernel_oserror *err = NULL;
    switch (reason) {
    case 0:
        err = miscop_addfont(core_ws,
                             (const char *)(uintptr_t)regs->r[1],
                             (const char *)(uintptr_t)regs->r[2],
                             regs->r[3],
                             regs->r[4]);
        break;
    case 1:
        if (core_ws->currenthandle != 0u) {
            err = miscop_removefontsR2(&core_ws->currentws->jobfontlist);
        } else {
            err = miscop_removefontsR2(&core_ws->fontlist);
        }
        break;
    case 2:
        err = miscop_enumfonts(core_ws, regs);
        break;
    default:
        err = LookupSingle(core_ws, &ErrorBlock_PrintBadMiscOp);
        break;
    }

    return err;
}
