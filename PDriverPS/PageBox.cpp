#include "PDriverPS/PageBox.h"

#include <stddef.h>

#include "Core/OS.h"
#include "PDriverPS/Colour.h"
#include "PDriverPS/Font.h"
#include "PDriverPS/PDriverPS.h"
#include "PDriverPS/Private.h"
#include "PDriverPS/Vdu5.h"

extern const uint32_t OSFind_ReadFile;
extern const uint32_t PDriverMiscOp_PS_Font;

_kernel_oserror *pdriver_escape_error(void);
_kernel_oserror *pagebox_generateprologue(CoreGlobalWorkspace *core_ws);

/* Page control and box generation routines for the PostScript printer driver. */

#if PSDebugEscapes
static _kernel_oserror *readescapestate(int *escaped) {
    _kernel_oserror *err = XOS_ReadEscapeState(escaped);
    if (!err) {
        volatile uint32_t *debug_ptr = (volatile uint32_t *)(uintptr_t)0x100000;
        *debug_ptr = (*escaped) ? 1u : 0u;
    }
    return err;
}
#endif

static _kernel_oserror *pagebox_insertfile_close(int32_t file_handle) {
    return XOS_Find(0, (const void *)(uintptr_t)file_handle, NULL);
}

/* Merge a rectangle-space point into the page bounding box.
 * The rectangle transform is applied, then the bottom-left offset added.
 * Intermediate units are in 1/(1000*2^12) points to preserve precision.
 */
static void pagebox_mergepointintopagebbox(int32_t x,
                                           int32_t y,
                                           const CoreUserRectangle *rect,
                                           int32_t *left,
                                           int32_t *bottom,
                                           int32_t *right,
                                           int32_t *top) {
    int32_t ax_lo = 0, ax_hi = 0;
    int32_t bx_lo = 0, bx_hi = 0;
    int32_t cy_lo = 0, cy_hi = 0;
    int32_t dy_lo = 0, dy_hi = 0;

    arith_dpmult(rect->recttransform[0], x, &ax_lo, &ax_hi);
    arith_dpmult(rect->recttransform[1], x, &bx_lo, &bx_hi);
    arith_dpmult(rect->recttransform[2], y, &cy_lo, &cy_hi);
    arith_dpmult(rect->recttransform[3], y, &dy_lo, &dy_hi);

    int64_t axcy = ((int64_t)ax_hi << 32) | (uint32_t)ax_lo;
    axcy += ((int64_t)cy_hi << 32) | (uint32_t)cy_lo;

    int64_t bxdy = ((int64_t)bx_hi << 32) | (uint32_t)bx_lo;
    bxdy += ((int64_t)dy_hi << 32) | (uint32_t)dy_lo;

    int64_t scaled_x = axcy * 25;
    int64_t scaled_y = bxdy * 25;

    scaled_x += ((int64_t)rect->rectbottomleft[0] << 12);
    scaled_y += ((int64_t)rect->rectbottomleft[1] << 12);

    const uint32_t divisor = 1000u << 12;
    int32_t xq = 0;
    int32_t yq = 0;
    uint32_t xrem = 0;
    uint32_t yrem = 0;

    arith_dpdivmod((int32_t)scaled_x, (int32_t)(scaled_x >> 32),
                   divisor, &xq, &xrem);
    arith_dpdivmod((int32_t)scaled_y, (int32_t)(scaled_y >> 32),
                   divisor, &yq, &yrem);

    if (*left > xq) {
        *left = xq;
    }
    if (*bottom > yq) {
        *bottom = yq;
    }

    if (xrem != 0) {
        xq += 1;
    }
    if (yrem != 0) {
        yq += 1;
    }

    if (*right < xq) {
        *right = xq;
    }
    if (*top < yq) {
        *top = yq;
    }
}

static _kernel_oserror *pagebox_generateprologue_newstyle(CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;

#if PSDebugPageBox
    _kernel_oserror *err = output_immstring("XXXX Entered pagebox_generateprologue_newstyle\n", ps_ws);
    if (err) {
        return err;
    }
#endif

    ps_job_ws->jobverbose = 0;

    _kernel_oserror *err = pagebox_insertfile(prologue2_filename, core_ws);
    if (err) {
        return err;
    }

    uint32_t node = ps_job_ws->declaredfonts;
    if (node != 0) {
        err = output_character('\n', ps_ws);
        if (err) {
            return err;
        }
        err = output_immstring("PDdict begin userdict begin\n", ps_ws);
        if (err) {
            return err;
        }
    }

    while (node != 0) {
        const uint8_t *entry = (const uint8_t *)(uintptr_t)node;
        const uint32_t *words = (const uint32_t *)entry;
        uint32_t flags_word = words[1];
        const char *name = (const char *)(entry + 8);

        uint32_t flags = 0;
        if (ps_job_ws->jobaccents != 0) {
            flags = 16u;
        }
        flags |= 1u | 4u;

        if ((flags_word & 1u) != 0) {
            flags |= 2u;
        }
        if ((flags_word & 2u) != 0) {
            flags |= 8u;
        }

        (void)XMakePSFont_MakeFont(ps_ws->core.currenthandle, name, 0, 0, flags);

        node = words[0];
    }

    if (ps_job_ws->declaredfonts != 0) {
        err = output_immstring("end end\n", ps_ws);
        if (err) {
            return err;
        }
    }

    return output_character('\n', ps_ws);
}

_kernel_oserror *pagebox_setup(int32_t copies,
                              uint32_t page_sequence,
                              const char *page_number,
                              CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    (void)copies;
    (void)page_sequence;

    core_ws->counting_pass = 0u;

#if PSDebugPageBox
    _kernel_oserror *err = output_immstring("% pagebox_setup\n", ps_ws);
    if (err) {
        return err;
    }
#endif

    if (ps_job_ws->sendprologue == 0xFFu) {
        ps_job_ws->sendprologue = 0;
        _kernel_oserror *err = pagebox_generateprologue(core_ws);
        if (err) {
            return err;
        }
    }

    ps_job_ws->currentrect = core_job_ws->rectlist;

    int32_t left = 0x7FFFFFFF;
    int32_t bottom = 0x7FFFFFFF;
    int32_t right = (int32_t)0x80000000u;
    int32_t top = (int32_t)0x80000000u;

    const CoreUserRectangle *rect = core_job_ws->rectlist;
    while (rect != NULL) {
        pagebox_mergepointintopagebbox(0, 0, rect, &left, &bottom, &right, &top);
        pagebox_mergepointintopagebbox(rect->rectbox[0], 0, rect,
                                       &left, &bottom, &right, &top);
        pagebox_mergepointintopagebbox(rect->rectbox[0], rect->rectbox[1], rect,
                                       &left, &bottom, &right, &top);
        pagebox_mergepointintopagebbox(0, rect->rectbox[1], rect,
                                       &left, &bottom, &right, &top);
        rect = rect->nextrectangle;
    }

    if (ps_job_ws->jobboundingbox[0] > left) {
        ps_job_ws->jobboundingbox[0] = left;
    }
    if (ps_job_ws->jobboundingbox[1] > bottom) {
        ps_job_ws->jobboundingbox[1] = bottom;
    }
    if (ps_job_ws->jobboundingbox[2] < right) {
        ps_job_ws->jobboundingbox[2] = right;
    }
    if (ps_job_ws->jobboundingbox[3] < top) {
        ps_job_ws->jobboundingbox[3] = top;
    }

    _kernel_oserror *err = output_immstring("%%Page: ", ps_ws);
    if (err) {
        return err;
    }
    if (page_number != NULL) {
        err = output_string(page_number, 33, 126, ps_ws);
        if (err) {
            return err;
        }
    } else {
        err = output_character('?', ps_ws);
        if (err) {
            return err;
        }
    }
    err = output_character(' ', ps_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)core_job_ws->numberofpages, ps_ws);
    if (err) {
        return err;
    }
    err = output_character('\n', ps_ws);
    if (err) {
        return err;
    }

    if (left > right) {
        left = 0;
        bottom = 0;
        right = 0;
        top = 0;
    }

    err = output_immstring("%%PageBoundingBox: ", ps_ws);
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

    err = output_immstring("PDdict begin\n", ps_ws);
    if (err) {
        return err;
    }

    err = output_save(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }

    int32_t leftX = core_job_ws->pageSize.leftX;
    int32_t bottomY = core_job_ws->pageSize.bottomY;
    int32_t rightX = core_job_ws->pageSize.rightX;
    int32_t topY = core_job_ws->pageSize.topY;

    err = output_numberspace(leftX, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("MP ", ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(bottomY, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("MP ", ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(rightX, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("MP ", ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(topY, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("MP \n", ps_ws);
    if (err) {
        return err;
    }

    return output_immstring("PS\n", ps_ws);
}

_kernel_oserror *pagebox_nextbox(int32_t copies_in,
                                int32_t *copies_out,
                                uint32_t *rect_id_out,
                                int32_t *left_out,
                                int32_t *bottom_out,
                                int32_t *right_out,
                                int32_t *top_out,
                                CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
#if PSDebugPageBox
    _kernel_oserror *err = output_immstring("% pagebox_nextbox\n", , ps_ws);
    if (err) {
        return err;
    }
#endif

    CoreUserRectangle *rect = ps_job_ws->currentrect;
    if (rect != NULL) {
        ps_job_ws->currentrect = rect->nextrectangle;
    }

    CoreUserRectangle *rectlist = core_job_ws->rectlist;

    if (rect != rectlist) {
        _kernel_oserror *err = pagebox_setmaxbox(core_ws);
        if (err) {
            return err;
        }
        err = output_restore(ps_job_ws, ps_ws);
        if (err) {
            return err;
        }
    }

    if (rect == NULL) {
        _kernel_oserror *err = output_restore(ps_job_ws, ps_ws);
        if (err) {
            return err;
        }
        err = output_numberspace(copies_in, ps_ws);
        if (err) {
            return err;
        }
        err = output_immstring("Copies\n", ps_ws);
        if (err) {
            return err;
        }
        err = output_immstring("end\n", ps_ws);
        if (err) {
            return err;
        }
        if (copies_out) {
            *copies_out = 0;
        }
        return NULL;
    }

    vdu5_changed(core_ws, (uint32_t)-1);

    _kernel_oserror *err = output_save(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }

    core_job_ws->usersbg = rect->rectanglebg;

    core_job_ws->usersbottomleft[0] = rect->rectbottomleft[0];
    core_job_ws->usersbottomleft[1] = rect->rectbottomleft[1];

    err = output_numberspace(rect->rectbottomleft[0], ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("MP ", ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(rect->rectbottomleft[1], ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("MP T\n", ps_ws);
    if (err) {
        return err;
    }

    core_job_ws->userstransform[0] = rect->recttransform[0];
    core_job_ws->userstransform[1] = rect->recttransform[1];
    core_job_ws->userstransform[2] = rect->recttransform[2];
    core_job_ws->userstransform[3] = rect->recttransform[3];

    err = output_coordpair(rect->recttransform[0], rect->recttransform[1], ps_ws);
    if (err) {
        return err;
    }
    err = output_coordpair(rect->recttransform[2], rect->recttransform[3], ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("UM\n", ps_ws);
    if (err) {
        return err;
    }

#if PSCoordSpeedUps
    ps_job_ws->coordsystem = 0;
#endif

    core_job_ws->usersoffset[0] = rect->rectoffset[0];
    core_job_ws->usersoffset[1] = rect->rectoffset[1];
    core_job_ws->usersbox[0] = rect->rectbox[0];
    core_job_ws->usersbox[1] = rect->rectbox[1];

    err = output_coordpair(rect->rectbox[0], rect->rectbox[1], ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("MC\n", ps_ws);
    if (err) {
        return err;
    }

    ps_job_ws->jobclipped = 0;

    if (copies_out) {
        *copies_out = copies_in;
    }
    if (rect_id_out) {
        *rect_id_out = rect->rectangleid;
    }
    if (left_out) {
        *left_out = 0;
    }
    if (bottom_out) {
        *bottom_out = 0;
    }
    if (right_out) {
        *right_out = rect->rectbox[0];
    }
    if (top_out) {
        *top_out = rect->rectbox[1];
    }

    return NULL;
}

_kernel_oserror *pagebox_setmaxbox(CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
#if PSDebugPageBox
    _kernel_oserror *err = output_immstring("% pagebox_setmaxbox\n", core_ws);
    if (err) {
        return err;
    }
#endif

#if PSCoordSpeedUps
    _kernel_oserror *err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
#endif

    if (ps_job_ws->jobclipped != 0) {
        _kernel_oserror *err = output_grestore(ps_job_ws, ps_ws);
        if (err) {
            return err;
        }
        ps_job_ws->jobclipped = 0;
    }

    return NULL;
}

_kernel_oserror *pagebox_cleartobg(CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
#if PSDebugPageBox
    _kernel_oserror *err = output_immstring("% pagebox_cleartobg\n", core_ws);
    if (err) {
        return err;
    }
#endif

    _kernel_oserror *err = colour_setrealrgb(core_job_ws->usersbg, core_ws);
    if (err) {
        return err;
    }
#if PSCoordSpeedUps
    err = colour_ensure(core_ws);
    if (err) {
        return err;
    }
#endif

    return output_immstring("CP fill\n", ps_ws);
}

_kernel_oserror *pagebox_setnewbox(int32_t left,
                                  int32_t bottom,
                                  int32_t right,
                                  int32_t top,
                                  CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
#if PSDebugPageBox
    _kernel_oserror *err = output_immstring("% pagebox_setnewbox\n", core_ws);
    if (err) {
        return err;
    }
#endif

    _kernel_oserror *err = pagebox_setmaxbox(core_ws);
    if (err) {
        return err;
    }
    err = output_gsave(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
    ps_job_ws->jobclipped = 1;

    err = output_coordpair(left, bottom, ps_ws);
    if (err) {
        return err;
    }
    err = output_coordpair(right, top, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("Cp\n", ps_ws);
}

_kernel_oserror *pagebox_generateprologue(CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = output_immstring("%%BeginProlog\n", ps_ws);
    if (err) {
        return err;
    }

    if (core_job_ws->illustrationjob == 0) {
        err = pagebox_insertfile(psfeed_filename, core_ws);
        if (err) {
            return err;
        }
    }

    if ((int32_t)ps_job_ws->declaredfonts >= 0) {
        /* New style. */
        err = pagebox_generateprologue_newstyle(core_ws);
        if (err) {
            return err;
        }
    } else {
        /* Old style application. */
        if (ps_job_ws->jobverbose != 0) {
            err = pagebox_insertfile(prologue_filename, core_ws);
            if (err) {
                return err;
            }
            err = pagebox_insertfile(prologue2_filename, core_ws);
            if (err) {
                return err;
            }
        } else {
#if PSDebugPageBox
            err = output_immstring("XXXX Entered pagebox_generateprologue_oldstyle\n", core_ws);
            if (err) {
                return err;
            }
#endif

            char buffer[48];
            int32_t list_context = 0;
            ps_job_ws->declaredfonts = 0;

            for (;;) {
                int32_t context = list_context;
                err = XFont_ListFonts(buffer, &context, -1);
                if (err) {
                    return err;
                }
                if (context == -1) {
                    break;
                }
                list_context = context;

                const char *listfont = buffer;
                const char *name_ptr = listfont;
                if (font_locatename(&name_ptr) != 0) {
                    continue;
                }

                const CoreFontBlockHeader *block = core_job_ws->jobfontlist;
                while (block != NULL) {
                    if (block->fontblock_flags != PDriverMiscOp_PS_Font) {
                        block = block->fontblock_next;
                        continue;
                    }

                    const char *block_name =
                        (const char *)((const uint8_t *)block + sizeof(CoreFontBlockHeader));
                    const char *block_name_ptr = block_name;
                    int loc_err = font_locatename(&block_name_ptr);
                    if (loc_err != 0) {
                        block = block->fontblock_next;
                        continue;
                    }

                    if (font_compareR4andR5(name_ptr, block_name_ptr) == 0) {
                        (void)font_declare(listfont, 0, core_ws);
                        break;
                    }
                    block = block->fontblock_next;
                }
            }
            err = pagebox_generateprologue_newstyle(core_ws);
            if (err) {
                return err;
            }
        }
    }

    err = output_immstring("%%EndProlog\n", ps_ws);
    if (err) {
        return err;
    }
    err = output_character('\n', ps_ws);
    if (err) {
        return err;
    }

    if (core_job_ws->illustrationjob != 0) {
        return NULL;
    }

    err = output_immstring("%%BeginSetup\n", ps_ws);
    if (err) {
        return err;
    }

    err = pagebox_insertfile(pspaper_filename, core_ws);
    if (err) {
        return err;
    }

    err = output_immgstring("<PDriver$PSextra>", ps_ws);
    if (err) {
        return err;
    }
    err = output_character('\n', ps_ws);
    if (err) {
        return err;
    }

    err = output_immstring("%%EndSetup\n", ps_ws);
    if (err) {
        return err;
    }
    return output_character('\n', ps_ws);
}

const char prologue_filename[] = "<PDriver$PSprologue>";
const char prologue2_filename[] = "<PDriver$PSprologue2>";
const char epilogue_filename[] = "<PDriver$PSepilogue>";
const char psfeed_filename[] = "<PDriver$PSFeed>";
const char pspaper_filename[] = "<PDriver$PSPaper>";

_kernel_oserror *pagebox_insertfile(const char *filename,
                                   CoreGlobalWorkspace *core_ws) {
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;

    int32_t len = (int32_t)sizeof(ps_ws->expansionbuffer);
    int truncated = 0;
    err = XOS_GSTrans(filename, (char *)ps_ws->expansionbuffer, &len, 0, &truncated);
    if (err) {
        return err;
    }
    if (len == 0) {
        return NULL;
    }
    if (len >= (int32_t)sizeof(ps_ws->expansionbuffer)) {
        len = (int32_t)sizeof(ps_ws->expansionbuffer) - 1;
    }
    ps_ws->expansionbuffer[len] = '\0';

    int32_t file_handle = 0;
    err = XOS_Find(OSFind_ReadFile, ps_ws->expansionbuffer, &file_handle);
    if (err) {
        return err;
    }

    for (;;) {
        int escaped = 0;
#if PSDebugEscapes
        err = readescapestate(&escaped);
#else
        err = XOS_ReadEscapeState(&escaped);
#endif
        if (err) {
            goto close_and_error;
        }
        if (escaped) {
            err = pdriver_escape_error();
            goto close_and_error;
        }

        uint8_t ch = 0;
        int eof = 0;
        err = XOS_BGet(file_handle, &ch, &eof);
        if (err) {
            goto close_and_error;
        }
        if (eof) {
            goto close_and_return;
        }
        if (ch == '\n') {
            continue;
        }
        if (ch == '%') {
            goto linestartpercent;
        }
        err = output_character(ch, ps_ws);
        if (err) {
            goto close_and_error;
        }

copy:
        err = XOS_BGet(file_handle, &ch, &eof);
        if (err) {
            goto close_and_error;
        }
        if (eof) {
            goto close_and_return;
        }
        if (ch == '%') {
            goto ignoreuptonewline;
        }
        err = output_character(ch, ps_ws);
        if (err) {
            goto close_and_error;
        }
        if (ch != '\n') {
            goto copy;
        }
        continue;

linestartpercent:
        err = XOS_BGet(file_handle, &ch, &eof);
        if (err) {
            goto close_and_error;
        }
        if (eof) {
            goto close_and_return;
        }
        if (ch == '\n') {
            continue;
        }
        if (ch != '%' && ch != '!') {
            goto ignoreline;
        }
        err = output_character('%', ps_ws);
        if (err) {
            goto close_and_error;
        }
        err = output_character(ch, ps_ws);
        if (err) {
            goto close_and_error;
        }

copyverbatim:
        err = XOS_BGet(file_handle, &ch, &eof);
        if (err) {
            goto close_and_error;
        }
        if (eof) {
            goto close_and_return;
        }
        err = output_character(ch, ps_ws);
        if (err) {
            goto close_and_error;
        }
        if (ch != '\n') {
            goto copyverbatim;
        }
        continue;

ignoreuptonewline:
        err = XOS_BGet(file_handle, &ch, &eof);
        if (err) {
            goto close_and_error;
        }
        if (eof) {
            goto close_and_return;
        }
        if (ch != '\n') {
            goto ignoreuptonewline;
        }
        err = output_character(ch, ps_ws);
        if (err) {
            goto close_and_error;
        }
        continue;

ignoreline:
        err = XOS_BGet(file_handle, &ch, &eof);
        if (err) {
            goto close_and_error;
        }
        if (eof) {
            goto close_and_return;
        }
        if (ch != '\n') {
            goto ignoreline;
        }
        continue;
    }

close_and_error:
    (void)pagebox_insertfile_close(file_handle);
    return err;

close_and_return:
    (void)pagebox_insertfile_close(file_handle);
    return NULL;
}
