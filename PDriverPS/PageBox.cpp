#include "Core/PDriver.h"
#include "PageBox.h"

#include "Colour.h"
#include "Font.h"
#include "GlobalWS.h"
#include "JobWS.h"
#include "PDriverPS.h"
#include "Private.h"

#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <stddef.h>

extern const uint32_t OSFind_ReadFile;

MyError pagebox_generateprologue(CoreWS& ws);

/* Page control and box generation routines for the PostScript printer driver. */

#if PSDebugEscapes
static MyError readescapestate(int *escaped) {
    MyError err = XOS_ReadEscapeState(escaped);
    if (!err) {
        volatile uint32_t *debug_ptr = (volatile uint32_t *)(uintptr_t)0x100000;
        *debug_ptr = (*escaped) ? 1u : 0u;
    }
    return err;
}
#endif

static MyError pagebox_insertfile_close(int32_t file_handle) {
    return XOS_Find(0, (const void *)(uintptr_t)file_handle, nullptr);
}

// Subroutine to merge a point specified in the rectangle co-ordinate system
// (OS units before transformation, relative to the rectangle's bottom left
// corner) into the page bounding box so far (in points, relative to the
// bottom left corner of the paper).
//   Entry: R0,R1 = point
//          R4-R7 = page bounding box so far
//          R9 points to rectangle
//   Exit:  R4-R7 updated
//          All other registers preserved
//
// This requires some rather messy arithmetic. We start with the specified
// point, which is given in OS units before transformation - i.e. units of 2/5
// point. Then the rectangle's transformation is applied, resulting in a
// transformed point given in units of 1/(5*2^15) point. Then we need to add
// in the bottom left point of the rectangle, given in units of 1/1000 point.
// This is done by adding 25 times the transformed point and 2^12 times the
// bottom left point, giving us the desired position in units of 1/(1000*2^12)
// point.
//   Finally, we divide by 1000*2^12 to get the required position in points,
// and merge the result into the bounding box so far. During this, we take
// care to use a rounded up quotient for upper bounds and a rounded down
// position for lower bounds.
//   These calculations definitely require double precision work. By strict
// mathematical standards, they require triple precision, but this has not
// been done because paper that big just isn't used!
static void pagebox_mergepointintopagebbox(OS::Unit x,
                                           OS::Unit y,
                                           const UserRectangle& rect,
                                           IntRect& out)
{
    int64_t ax, bx, cy, dy;

    ax = rect.recttransform.a.raw() * x.raw();
    bx = rect.recttransform.b.raw() * x.raw();
    cy = rect.recttransform.c.raw() * y.raw();
    dy = rect.recttransform.d.raw() * y.raw();

    int64_t scaledX = (ax + cy) * 25;
    int64_t scaledY = (bx + dy) * 25;

    scaledX += ((int64_t)rect.rectbottomleft.x.raw() << 12);
    scaledY += ((int64_t)rect.rectbottomleft.y.raw() << 12);

    const int32_t divisor = 1000 << 12;

    int64_t qX = scaledX / divisor;
    int64_t qY = scaledY / divisor;
    int64_t remX = scaledX % divisor;
    int64_t remY = scaledY % divisor;

    // Match arith_dpdivmod(): quotient rounded down, remainder always >= 0.
    if (remX < 0) {
        remX += divisor;
        qX -= 1;
    }
    if (remY < 0) {
        remY += divisor;
        qY -= 1;
    }

    if (out.x0 > qX)
        out.x0 = (int32_t)qX;

    if (out.y0 > qY)
        out.y0 = (int32_t)qY;

    if (remX != 0)
        qX += 1;

    if (remY != 0)
        qY += 1;

    if (out.x1 < qX)
        out.x1 = (int32_t)qX;

    if (out.y1 < qY)
        out.y1 = (int32_t)qY;
}

static MyError pagebox_generateprologue_newstyle(CoreWS& ws)
{
    JobWS& job = *(JobWS*)ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    PS::Document& document(job.document());
    PS::FontCatalogue& fonts(document.fonts());

#if PSDebugPageBox
    MyError err = output_immstring("XXXX Entered pagebox_generateprologue_newstyle\n", psWS);
    if (err) {
        return err;
    }
#endif

    document.setVerbose(false);

    MyError err = pagebox_insertfile(prologue2_filename, ws);
    if (err) {
        return err;
    }

    DeclaredFont *node = fonts.firstDeclaredFont();
    if (node != nullptr) {
        err = output_character('\n', psWS);
        if (err) {
            return err;
        }
        err = output_immstring("PDdict begin userdict begin\n", psWS);
        if (err) {
            return err;
        }
    }

    while (node != nullptr) {
        uint32_t flags_word = node->flags;
        const char *name = (const char *)node->chars();

        uint32_t flags = 0;
        if (document.accents()) {
            flags = 16u;
        }
        flags |= 1u | 4u;

        if ((flags_word & 1u) != 0) {
            flags |= 2u;
        }
        if ((flags_word & 2u) != 0) {
            flags |= 8u;
        }

        (void)XMakePSFont_MakeFont(job.jobhandle, name, nullptr, nullptr, flags);

        node = node->m_next;
    }

    if (fonts.hasDeclaredFontEntries()) {
        err = output_immstring("end end\n", psWS);
        if (err) {
            return err;
        }
    }

    return output_character('\n', psWS);
}

MyError pagebox_setup(int32_t copies,
                      uint32_t page_sequence,
                      const char *page_number,
                      CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    JobWS& job = *(JobWS*)&coreJob;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    PS::Document& document(job.document());
    (void)copies;
    (void)page_sequence;

    ws.m_countingPass = false;

#if PSDebugPageBox
    MyError err = output_immstring("% pagebox_setup\n", psWS);
    if (err) {
        return err;
    }
#endif

    if (document.shouldSendPrologue()) {
        document.markPrologueSent();
        MyError err = pagebox_generateprologue(ws);
        if (err) {
            return err;
        }
    }

    UserRectangle *rect = coreJob.rectlist.head();
    document.setCurrentRect(rect);

    IntRect bounds(0x7FFFFFFF, 0x7FFFFFFF, 0x80000000, 0x80000000);

    while (rect != nullptr) {
        pagebox_mergepointintopagebbox(0, 0, *rect, bounds);
        pagebox_mergepointintopagebbox(rect->rectbox.width, 0, *rect, bounds);
        pagebox_mergepointintopagebbox(rect->rectbox.width, rect->rectbox.height, *rect, bounds);
        pagebox_mergepointintopagebbox(0, rect->rectbox.height, *rect, bounds);
        rect = rect->next();
    }

    document.includeBoundingBox(bounds);

    MyError err;
    
    if ((err = output_immstring("%%Page: ", psWS)) != nullptr)
        return err;
    if (page_number != nullptr) {
        if ((err = output_string(page_number, 33, 126, psWS)) != nullptr)
            return err;
    } else {
        if ((err = output_character('?', psWS)) != nullptr)
            return err;
    }
    if ((err = output_character(' ', psWS)) != nullptr)
        return err;
    if ((err = output_number((int32_t)job.numberofpages, psWS)) != nullptr)
        return err;
    if ((err = output_character('\n', psWS)) != nullptr)
        return err;

    if (bounds.isEmpty())
        bounds.set(0, 0, 0, 0);

    if ((err = output_immstring("%%PageBoundingBox: ", psWS)) != nullptr)
        return err;
    if ((err = output_coordpair(bounds.x0, bounds.y0, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(bounds.x1, psWS)) != nullptr)
        return err;
    if ((err = output_number(bounds.y1, psWS)) != nullptr)
        return err;
    if ((err = output_character('\n', psWS)) != nullptr)
        return err;

    if ((err = output_immstring("PDdict begin\n", psWS)) != nullptr)
        return err;

    if ((err = output_save(job, psWS)) != nullptr)
        return err;

    if ((err = output_numberspace(job.pageSize.rect.x0, psWS)) != nullptr)
        return err;
    if ((err = output_immstring("MP ", psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(job.pageSize.rect.y0, psWS)) != nullptr)
        return err;
    if ((err = output_immstring("MP ", psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(job.pageSize.rect.x1, psWS)) != nullptr)
        return err;
    if ((err = output_immstring("MP ", psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(job.pageSize.rect.x1, psWS)) != nullptr)
        return err;
    if ((err = output_immstring("MP \n", psWS)) != nullptr)
        return err;

    return output_immstring("PS\n", psWS);
}

MyError pagebox_nextbox(uint32_t& copies,
                        uint32_t& rectId,
                        Geometry::Rect<OS::Unit>& box,
                        CoreJobWS& coreJob)
{
    MyError err;
    CoreWS& ws = CoreWS::instance();
    JobWS& jobWS = *(JobWS *)&coreJob;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    PS::Document& document(jobWS.document());
#if PSDebugPageBox
    MyError err = output_immstring("% pagebox_nextbox\n", psWS);
    if (err) {
        return err;
    }
#endif

    const UserRectangle *rect = document.takeCurrentRect();

    UserRectangle *rectlist = coreJob.rectlist.head();

    if (rect != rectlist) {
        if ((err = pagebox_setmaxbox(coreJob)) != nullptr)
            return err;
        if ((err = output_restore(jobWS, psWS)) != nullptr)
            return err;
    }

    if (rect == nullptr) {
        if ((err = output_restore(jobWS, psWS)) != nullptr)
            return err;
        if ((err = output_numberspace(copies, psWS)) != nullptr)
            return err;
        if ((err = output_immstring("Copies\n", psWS)) != nullptr)
            return err;
        if ((err = output_immstring("end\n", psWS)) != nullptr)
            return err;

        copies = 0;

        return nullptr;
    }

    vdu5_changed(coreJob, (uint32_t)-1);

    if ((err = output_save(jobWS, psWS)) != nullptr)
        return err;

    coreJob.usersbg = rect->rectanglebg;

    coreJob.usersbottomleft.x = rect->rectbottomleft.x;
    coreJob.usersbottomleft.y = rect->rectbottomleft.y;

    if ((err = output_numberspace(rect->rectbottomleft.x.raw(), psWS)) != nullptr)
        return err;
    if ((err = output_immstring("MP ", psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(rect->rectbottomleft.y.raw(), psWS)) != nullptr)
        return err;
    if ((err = output_immstring("MP T\n", psWS)) != nullptr)
        return err;

    coreJob.userstransform = rect->recttransform;

    if ((err = output_coordpair(rect->recttransform.a.raw(), rect->recttransform.b.raw(), psWS)) != nullptr)
        return err;
    if ((err = output_coordpair(rect->recttransform.c.raw(), rect->recttransform.d.raw(), psWS)) != nullptr)
        return err;
    if ((err = output_immstring("UM\n", psWS)) != nullptr)
        return err;

#if PSCoordSpeedUps
    jobWS.coordsystem = 0;
#endif

    coreJob.usersoffset.dx = rect->rectoffset.dx;
    coreJob.usersoffset.dy = rect->rectoffset.dy;
    coreJob.usersbox.width = rect->rectbox.width;
    coreJob.usersbox.height = rect->rectbox.height;

    if ((err = output_coordpair(rect->rectbox, psWS)) != nullptr)
        return err;
    if ((err = output_immstring("MC\n", psWS)) != nullptr)
        return err;

    document.setClipped(false);

    rectId = rect->rectangleid;

    box.set(0, 0, rect->rectbox.width, rect->rectbox.height);

    return nullptr;
}

MyError pagebox_setmaxbox(CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    JobWS& jobWS = *(JobWS *)&coreJob;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    PS::Document& document(jobWS.document());
#if PSDebugPageBox
    MyError err = output_immstring("% pagebox_setmaxbox\n", psWS);
    if (err) {
        return err;
    }
#endif

#if PSCoordSpeedUps
    MyError err = ensure_OScoords(jobWS, psWS);
    if (err) {
        return err;
    }
#endif

    if (document.clipped()) {
        MyError err = output_grestore(jobWS, psWS);
        if (err) {
            return err;
        }
        document.setClipped(false);
    }

    return nullptr;
}

MyError pagebox_cleartobg(CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSDebugPageBox
    MyError err = output_immstring("% pagebox_cleartobg\n", psWS);
    if (err) {
        return err;
    }
#endif

    MyError err = colour_setrealrgb(coreJob.usersbg, coreJob);
    if (err) {
        return err;
    }
#if PSCoordSpeedUps
    err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif

    return output_immstring("CP fill\n", psWS);
}

MyError pagebox_setnewbox(const Geometry::Rect<OS::Unit>& box, CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();
    JobWS& jobWS = *(JobWS *)&coreJob;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    PS::Document& document(jobWS.document());
#if PSDebugPageBox
    MyError err = output_immstring("% pagebox_setnewbox\n", psWS);
    if (err) {
        return err;
    }
#endif

    MyError err;
    if ((err = pagebox_setmaxbox(coreJob)) != nullptr)
        return err;
    if ((err = output_gsave(jobWS, psWS)) != nullptr)
        return err;
    document.setClipped(true);

    if ((err = output_coordpair(box.bottomLeft(), psWS)) != nullptr)
        return err;
    if ((err = output_coordpair(box.topRight(), psWS)) != nullptr)
        return err;
    return output_immstring("Cp\n", psWS);
}

MyError pagebox_generateprologue(CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentJob();
    JobWS *ps_job_ws = (JobWS *)ws.currentJob();
    PDriverWS& psWS = *(PDriverWS *)&ws;
    PS::Document& document(ps_job_ws->document());
    PS::FontCatalogue& fonts(document.fonts());
    MyError err = output_immstring("%%BeginProlog\n", psWS);
    if (err) {
        return err;
    }

    if (core_job_ws->illustrationjob == 0) {
        if ((err = pagebox_insertfile(psfeed_filename, ws)) != nullptr)
            return err;
    }

    if (fonts.hasDeclaredFonts()) {
        /* New style. */
        if ((err = pagebox_generateprologue_newstyle(ws)) != nullptr)
            return err;
    } else {
        /* Old style application. */
        if (document.verbose()) {
            if ((err = pagebox_insertfile(prologue_filename, ws)) != nullptr)
                return err;
            if ((err = pagebox_insertfile(prologue2_filename, ws)) != nullptr)
                return err;
        } else {
#if PSDebugPageBox
            err = output_immstring("XXXX Entered pagebox_generateprologue_oldstyle\n", psWS);
            if (err) {
                return err;
            }
#endif

            char buffer[48];
            int32_t list_context = 0;
            fonts.resetDeclaredFonts();

            for (;;) {
                int32_t context = list_context;
                if ((err = XFont_ListFonts(buffer, &context, -1)) != nullptr)
                    return err;
                if (context == -1) {
                    break;
                }
                list_context = context;

                const char* listfont = buffer;
                const char* namePtr = Font::Identifier(listfont).locateName();
                if (namePtr == nullptr) {
                    continue;
                }

                const FontBlock* block = core_job_ws->jobfontlist.head();
                while (block != nullptr) {
                    if (block->word() != PDriverMiscOp_PS_Font) {
                        block = block->next();
                        continue;
                    }

                    const char* blockNamePtr = Font::Identifier(block->riscos()).locateName();
                    if (blockNamePtr == nullptr) {
                        block = block->next();
                        continue;
                    }

                    if (Font::Identifier::compareSegmentCaseless(namePtr, blockNamePtr) == 0) {
                        (void)font_declare(listfont, 0, *ws.currentJob());
                        break;
                    }
                    block = block->next();
                }
            }
            if ((err = pagebox_generateprologue_newstyle(ws)) != nullptr)
                return err;
        }
    }

    if ((err = output_immstring("%%EndProlog\n", psWS)) != nullptr)
        return err;
    if ((err = output_character('\n', psWS)) != nullptr)
        return err;

    if (core_job_ws->illustrationjob != 0) {
        return nullptr;
    }

    if ((err = output_immstring("%%BeginSetup\n", psWS)) != nullptr)
        return err;

    if ((err = pagebox_insertfile(pspaper_filename, ws)) != nullptr)
        return err;

    if ((err = output_immgstring("<PDriver$PSextra>", psWS)) != nullptr)
        return err;
    if ((err = output_character('\n', psWS)) != nullptr)
        return err;

    if ((err = output_immstring("%%EndSetup\n", psWS)) != nullptr)
        return err;
    return output_character('\n', psWS);
}

const char prologue_filename[] = "<PDriver$PSprologue>";
const char prologue2_filename[] = "<PDriver$PSprologue2>";
const char epilogue_filename[] = "<PDriver$PSepilogue>";
const char psfeed_filename[] = "<PDriver$PSFeed>";
const char pspaper_filename[] = "<PDriver$PSPaper>";

MyError pagebox_insertfile(const char *filename,
                                   CoreWS& ws)
{
    PDriverWS& psWS = *(PDriverWS *)&ws;
    MyError err = nullptr;

    int32_t len = (int32_t)sizeof(psWS.expansionbuffer);
    int truncated = 0;
    err = XOS_GSTrans(filename, (char *)psWS.expansionbuffer, &len, 0, &truncated);
    if (err)
        return err;

    if (len == 0)
        return nullptr;

    if (len >= (int32_t)sizeof(psWS.expansionbuffer)) {
        len = (int32_t)sizeof(psWS.expansionbuffer) - 1;
    }
    psWS.expansionbuffer[len] = '\0';

    int32_t file_handle = 0;
    err = XOS_Find(OSFind_ReadFile, psWS.expansionbuffer, &file_handle);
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
            err = MyError(ErrorBlock_Escape);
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
        err = output_character(ch, psWS);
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
        err = output_character(ch, psWS);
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
        err = output_character('%', psWS);
        if (err) {
            goto close_and_error;
        }
        err = output_character(ch, psWS);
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
        err = output_character(ch, psWS);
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
        err = output_character(ch, psWS);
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
    return nullptr;
}
