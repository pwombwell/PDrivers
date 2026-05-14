#include "Core/PDriver.h"

#include "GlobalWS.h"
#include "JobWS.h"
#include "PDriverCapture.h"
//#include "cmhg.h"

#include "Common/OutputBuffer.h"
#include "Common/PlotDraw.h"
#include "Core/Device.h"
#include "Core/FontNameMap.h"
#include "Core/Job.h"
#include "Core/UserRectangle.h"
#include "Core/Workspace.h"

#include "RLib/Font/ReadDefn.h"
#include "RLibX/MakePSFont.h"
#include "RLibX/OSGBPB.h"
#include "RLibX/Utils/StringView.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

Module* Module::create(void* pw)
{
    return new PDriverWS(pw);
}

static MyError captureWrite(const CoreJobWS& job, const char* text)
{
    if (text == nullptr)
        return nullptr;

    uint32_t unwritten = 0;
    return OSGBPB::xwrite(job.jobhandle, text, (uint32_t)strlen(text), unwritten);
}

static MyError captureLog(const CoreJobWS& job, const char* name);

static MyError captureLogv(const CoreJobWS& job, const char* format, va_list args)
{
    debugLog("captureLogv file:%u fmt:'%s'", job.jobhandle, format);
    // TODO(capture-replay): move to a structured trace format. Sprite/JPEG/Image
    // operations need inline binary payload records, not just scalar arguments.
    static char line[320];
    int count = vsnprintf(line, sizeof(line), format, args);
    if (count < 0)
        return nullptr;

    if ((size_t)count >= sizeof(line)) {
        line[sizeof(line) - 2] = '\n';
        line[sizeof(line) - 1] = '\0';
    } else {
        line[count++] = '\n';
        line[count] = '\0';
    }

    return captureWrite(job, line);
}

static MyError captureLogf(const CoreJobWS& job, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    MyError err = captureLogv(job, format, args);
    va_end(args);
    return err;
}

#if CaptureTrace
MyError capturetrace_log(const CoreJobWS& job, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    MyError err = captureLogv(job, format, args);
    va_end(args);
    return err;
}
#endif

static void captureQuoteString(const Utils::StringView& text, char* line, size_t& out, size_t size)
{
    if (out < size)
        line[out++] = '\'';

    if (!text.isNull()) {
        for (size_t i = 0; i < text.length() && out + 2 < size; ++i) {
            unsigned char ch = (unsigned char)text.data()[i];
            if (ch < 32)
                break;
            if (ch == '\\' || ch == '\'') {
                line[out++] = '\\';
                line[out++] = (char)ch;
            } else if (ch >= 32 && ch < 127) {
                line[out++] = (char)ch;
            }
        }
    }

    if (out < size)
        line[out++] = '\'';
}

static void captureQuoteString(const char* text, char* line, size_t& out, size_t size)
{
    if (text == nullptr) {
        captureQuoteString(Utils::StringView(), line, out, size);
        return;
    }

    captureQuoteString(Utils::StringView(text, strlen(text)), line, out, size);
}

static MyError captureMakePSFontVariant(CoreJobWS& job,
                                        const char* name,
                                        uint32_t flags)
{
    char line[512];
    int count = snprintf(line, sizeof(line), "font_makeps_begin %u ", (unsigned)flags);
    if (count < 0)
        return nullptr;

    size_t out = (size_t)count;
    captureQuoteString(name, line, out, sizeof(line));
    if (out >= sizeof(line))
        out = sizeof(line) - 1;
    line[out] = '\0';

    MyError err = captureLog(job, line);
    if (err != nullptr)
        return err;

    (void)MakePSFont::xmakeFont(job.jobhandle, name, nullptr, nullptr, flags);
    return captureWrite(job, "font_makeps_end\n");
}

static MyError captureMakePSFont(CoreJobWS& job,
                                 const char* name,
                                 uint32_t fontFlags)
{
    if (name == nullptr)
        return nullptr;

    uint32_t flags = MakePSFont::Flags_RegistryEntries |
                     MakePSFont::Flags_Transient;
    if ((fontFlags & 1u) != 0)
        flags |= MakePSFont::Flags_NoDownload;
    if ((fontFlags & 2u) != 0)
        flags |= MakePSFont::Flags_Kerning;

    MyError err = captureMakePSFontVariant(job, name, flags);
    if (err != nullptr)
        return err;

    return captureMakePSFontVariant(job, name,
                                    flags | MakePSFont::Flags_UseRFRemap);
}

static MyError captureWriteQuotedBytes(OutputBuffer& out,
                                       const uint8_t* bytes,
                                       uint32_t length)
{
    MyError err = out.str('\'');
    for (uint32_t i = 0; i < length; i++) {
        if (err == nullptr)
            err = out.str("\\x");
        if (err == nullptr)
            err = out.hex(bytes != nullptr ? bytes[i] : 0);
    }
    if (err == nullptr)
        err = out.str('\'');
    return err;
}

static MyError captureEndLine(OutputBuffer& out)
{
    MyError err = out.str('\n');
    if (err == nullptr)
        err = out.flush();
    return err;
}

static MyError captureWriteSpritePayload(OutputBuffer& out,
                                          const Sprite::Selector& sprite)
{
    Sprite::ResolvedSelector resolved;
    MyError err = sprite.resolve(resolved);
    if (err != nullptr)
        return err;

    const Sprite::Header* header = resolved.header();
    if (header == nullptr)
        return MyError::OOM();

    uint32_t length = header->next;
    if (length < sizeof(Sprite::Header)) {
        const Sprite::Area* area = resolved.area().ptr();
        if (area != nullptr) {
            const uint8_t* areaBytes = (const uint8_t*)area;
            const uint8_t* headerBytes = (const uint8_t*)header;
            if (headerBytes >= areaBytes && headerBytes < areaBytes + area->used)
                length = (uint32_t)((areaBytes + area->used) - headerBytes);
        }
    }

    if (length < sizeof(Sprite::Header))
        return MyError::OOM();

    return captureWriteQuotedBytes(out, (const uint8_t*)header, length);
}

static MyError captureWriteScale(OutputBuffer& out, const Sprite::ScaleFactor* scale)
{
    MyError err = out.str(' ');
    if (err == nullptr)
        err = out.num(scale != nullptr ? scale->multiplierX : 1);
    if (err == nullptr)
        err = out.str(' ');
    if (err == nullptr)
        err = out.num(scale != nullptr ? scale->multiplierY : 1);
    if (err == nullptr)
        err = out.str(' ');
    if (err == nullptr)
        err = out.num(scale != nullptr ? scale->divisorX : 1);
    if (err == nullptr)
        err = out.str(' ');
    if (err == nullptr)
        err = out.num(scale != nullptr ? scale->divisorY : 1);
    return err;
}

static MyError captureWriteSourceRect(OutputBuffer& out, const Rect<OS::Unit>* sourceRect)
{
    MyError err = out.str(' ');
    if (err == nullptr)
        err = out.num(sourceRect != nullptr ? uint32_t(1) : uint32_t(0));
    if (err == nullptr)
        err = out.str(' ');
    if (err == nullptr)
        err = out.numSpace(sourceRect != nullptr ? sourceRect->x0.raw() : 0);
    if (err == nullptr)
        err = out.numSpace(sourceRect != nullptr ? sourceRect->y0.raw() : 0);
    if (err == nullptr)
        err = out.numSpace(sourceRect != nullptr ? sourceRect->x1.raw() : 0);
    if (err == nullptr)
        err = out.num(sourceRect != nullptr ? sourceRect->y1.raw() : 0);
    return err;
}

static MyError captureLogFontNameEntrys(CoreJobWS& job)
{
    if (job.jobfontlist.head() == nullptr)
        debugLog("No font mappings to output.");

    for (const FontNameEntry* block = job.jobfontlist.head();
         block != nullptr;
         block = block->next()) {
        if (block->riscos().isNull() || block->alien().isNull())
            continue;

        char line[320];
        int count = snprintf(line, sizeof(line),
                             "font_map %u ",
                             (unsigned)block->word());
        if (count < 0)
            continue;

        size_t out = (size_t)count;
        captureQuoteString(block->riscos().view(), line, out, sizeof(line));
        if (out + 1 < sizeof(line))
            line[out++] = ' ';
        captureQuoteString(block->alien().view(), line, out, sizeof(line));
        if (out >= sizeof(line))
            out = sizeof(line) - 1;
        line[out] = '\0';

        MyError err;
        if ((err = captureLog(job, line)) != nullptr)
            return err;
    }

    return nullptr;
}

static MyError captureLogFontState(CoreJobWS& job)
{
    const FontPaintState& fontPaint = CoreWS::instance().fontPaint();

    Font::ReadDefn defn;
    Utils::StringView fontName("", 0);
    int32_t sizeX = 0;
    int32_t sizeY = 0;
    if (defn.init(fontPaint.m_font) == nullptr) {
        fontName = defn.getIdentifier().text();
        sizeX = defn.pointsX().raw();
        sizeY = defn.pointsY().raw();
    }

    char line[512];
    int count = snprintf(line, sizeof(line),
                         "font_state %u %u %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld ",
                         (unsigned)fontPaint.m_font,
                         (unsigned)fontPaint.m_flags,
                         (long)fontPaint.m_paintEndPosition.x.raw(),
                         (long)fontPaint.m_paintEndPosition.y.raw(),
                         (long)fontPaint.m_matrix.a.raw(),
                         (long)fontPaint.m_matrix.b.raw(),
                         (long)fontPaint.m_matrix.c.raw(),
                         (long)fontPaint.m_matrix.d.raw(),
                         (long)fontPaint.m_matrix.e.raw(),
                         (long)fontPaint.m_matrix.f.raw(),
                         (long)sizeX,
                         (long)sizeY);
    if (count < 0)
        return nullptr;

    size_t out = (size_t)count;
    captureQuoteString(fontName, line, out, sizeof(line));
    if (out >= sizeof(line))
        out = sizeof(line) - 1;
    line[out] = '\0';
    return captureLog(job, line);
}

static MyError captureLog(const CoreJobWS& job, const char* name)
{
    return captureLogf(job, "%s", name);
}

static const char* capturePrintableOrNull(const char* text)
{
    return text != nullptr ? text : "<null>";
}

static MyError captureDrawMatrix(const Draw::Matrix* matrix, const CoreJobWS& job)
{
    if (matrix == nullptr)
        return captureLog(job, "draw_matrix null");

    return captureLogf(job, "draw_matrix %ld %ld %ld %ld %ld %ld",
                       (long)matrix->a.raw(),
                       (long)matrix->b.raw(),
                       (long)matrix->c.raw(),
                       (long)matrix->d.raw(),
                       (long)matrix->e.raw(),
                       (long)matrix->f.raw());
}

static MyError captureDrawDash(const Draw::DashPattern* dash, const CoreJobWS& job)
{
    if (dash == nullptr)
        return captureLog(job, "draw_dash null");

    MyError err = captureLogf(job, "draw_dash %ld %u",
                              (long)dash->startOffset().raw(),
                              (unsigned)dash->elementCount());
    if (err != nullptr)
        return err;

    for (uint32_t i = 0; i < dash->elementCount(); i++) {
        err = captureLogf(job, "draw_dash_element %ld",
                          (long)dash->element(i).raw());
        if (err != nullptr)
            return err;
    }

    return nullptr;
}

static MyError captureDrawCapJoin(const Draw::CapJoin* capJoin, const CoreJobWS& job)
{
    if (capJoin == nullptr)
        return captureLog(job, "draw_capjoin null");

    return captureLogf(job, "draw_capjoin %u %ld",
                       (unsigned)capJoin->m_capJoinWord,
                       (long)capJoin->miterLimit().raw());
}

static MyError captureDrawPath(Draw::Path path, const CoreJobWS& job)
{
    MyError err = captureLog(job, "draw_path_begin");
    if (err != nullptr)
        return err;

    for (;;) {
        Draw::DrawOp op = path.readOp();

        if (op > Draw::DrawOp_Line)
            return captureLogf(job, "draw_path_badop %u", (unsigned)op);

        switch (op) {
        case Draw::DrawOp_End:
            return captureLog(job, "draw_path_end");

        case Draw::DrawOp_Continue:
            path.continueAt();
            break;

        case Draw::DrawOp_Move:
        case Draw::DrawOp_MoveInternal:
        case Draw::DrawOp_Gap:
        case Draw::DrawOp_Line: {
            Draw::Point point = path.readPoint();
            const char* name = "draw_path_line";
            if (op == Draw::DrawOp_Move)
                name = "draw_path_move";
            else if (op == Draw::DrawOp_MoveInternal)
                name = "draw_path_move_internal";
            else if (op == Draw::DrawOp_Gap)
                name = "draw_path_gap";

            err = captureLogf(job, "%s %ld %ld",
                              name,
                              (long)point.x.raw(),
                              (long)point.y.raw());
            if (err != nullptr)
                return err;
            break;
        }

        case Draw::DrawOp_CloseWithGap:
            err = captureLog(job, "draw_path_close_gap");
            if (err != nullptr)
                return err;
            break;

        case Draw::DrawOp_CloseWithLine:
            err = captureLog(job, "draw_path_close_line");
            if (err != nullptr)
                return err;
            break;

        case Draw::DrawOp_Bezier: {
            Draw::Point c1 = path.readPoint();
            Draw::Point c2 = path.readPoint();
            Draw::Point end = path.readPoint();
            err = captureLogf(job, "draw_path_bezier %ld %ld %ld %ld %ld %ld",
                              (long)c1.x.raw(),
                              (long)c1.y.raw(),
                              (long)c2.x.raw(),
                              (long)c2.y.raw(),
                              (long)end.x.raw(),
                              (long)end.y.raw());
            if (err != nullptr)
                return err;
            break;
        }
        }
    }
}

static MyError captureDrawCommon(Draw::Path path,
                                 const Draw::Matrix* matrix,
                                 const Draw::DashPattern* dash,
                                 const CoreJobWS& job)
{
    MyError err = captureDrawMatrix(matrix, job);
    if (err != nullptr)
        return err;
    if ((err = captureDrawDash(dash, job)) != nullptr)
        return err;
    if ((err = captureDrawPath(path, job)) != nullptr)
        return err;

    return captureLog(job, "draw_end");
}

MyError configure_init(CoreWS& ws)
{
    const uint32_t pixelResX = 180;
    const uint32_t pixelResY = 180;
    const PDriverInfo::Features features = PDriverInfo::Colour_Colour |
                                           PDriverInfo::Plotting_TransformedSprites |
                                           PDriverInfo::Plotting_TransformedFonts |
                                           PDriverInfo::Plotting_DrawPageFlags |
                                           PDriverInfo::Features_ScreenDumps |
                                           PDriverInfo::Features_ArbitraryTransforms |
                                           PDriverInfo::Features_InsertIllustration |
                                           PDriverInfo::Features_MiscOp |
                                           PDriverInfo::Features_SetDevice |
                                           PDriverInfo::Features_DeclareFont;
    ws.globalInfo = SetPDriverInfo(pixelResX, pixelResY, features,
                                   "PDriverCapture", pixelResX, pixelResY, 0);

    ws.pageSize.size.width = 594960;
    ws.pageSize.size.height = 841920;
    ws.pageSize.rect.x0 = 17280;
    ws.pageSize.rect.y0 = 36000;
    ws.pageSize.rect.x1 = 577680;
    ws.pageSize.rect.y1 = 805920;

    return nullptr;
}

void configure_finalise(CoreWS& ws)
{
}

MyError configure_vetinfo(SetPDriverInfo& info)
{
    return nullptr;
}

MyError configure_makeerror(PDriverInfo::Features mask,
                            PDriverInfo::Features value,
                            PDriverInfo::Features features,
                            CoreWS& ws)
{
    return nullptr;
}

MyError configure_setprinter(CoreWS& ws)
{
    return nullptr;
}

MyError configure_setdriver(const OS::Regs& regs, CoreWS& ws)
{
    JobWS* job = (JobWS*)ws.currentJob();
    if (!job)
        return nullptr;

    return captureLogf(*job, "configure_setdriver %u %u %u %u %u %u",
                       regs[0], regs[0], regs[1], regs[2], regs[3], regs[4], regs[5]);
}

CoreJobWS* managejob_allocate(FileHandle file, bool illustration, CoreWS& ws)
{
    JobWS* job = new JobWS(file, illustration, ws);

    if (job)
        captureLogf(*job, "managejob_allocate %u - success", illustration ? 1u : 0u);

    return job;
}

void managejob_destroy(CoreJobWS* job)
{
    captureLog(*job, "managejob_destroy");

    delete job;
}

MyError managejob_init(const char* title, CoreJobWS& job)
{
    UNUSED(title);
    return captureLog(job, "managejob_init");
}

MyError managejob_finalise(CoreJobWS& job)
{
    return captureLog(job, "managejob_finalise");
}

MyError managejob_suspend(CoreJobWS& job)
{
    return captureLog(job, "managejob_suspend");
}

MyError managejob_resume(CoreJobWS& job)
{
    return captureLog(job, "managejob_resume");
}

MyError managejob_abort(CoreJobWS& job)
{
    return captureLog(job, "managejob_abort");
}

MyError pagebox_setup(int32_t copies,
                              uint32_t page_sequence,
                              const char* page_number,
                              CoreJobWS& coreJob)
{
    CoreWS& ws = CoreWS::instance();

    JobWS& job = (JobWS&)coreJob;

    job.m_currentRect = job.rectlist.head();
    ws.m_countingPass = false;

    MyError err = captureLogFontNameEntrys(job);
    if (err != nullptr)
        return err;

    return captureLogf(job, "pagebox_setup %ld %u '%s'",
                       (long)copies,
                       (unsigned)page_sequence,
                       capturePrintableOrNull(page_number));
}

MyError pagebox_nextbox(uint32_t& copies,
                        uint32_t& rectId,
                        Rect<OS::Unit>& box,
                        CoreJobWS& coreJob)
{
    JobWS& job = (JobWS&)coreJob;
    const uint32_t copiesIn = copies;

    UserRectangle* rect = job.m_currentRect;
    if (rect == nullptr) {
        copies = 0;
        return captureLogf(job, "pagebox_nextbox_result %u 0",
                           (unsigned)copiesIn);
    }

    job.m_currentRect = rect->next();

    job.usersbg = rect->rectanglebg;
    job.usersbottomleft = rect->rectbottomleft;
    job.userstransform = rect->recttransform;
    job.usersoffset = rect->rectoffset;
    job.usersbox = rect->rectbox;

    rectId = rect->rectangleid;
    box = Rect<OS::Unit>(Offset<OS::Unit>(0, 0), rect->rectbox);

    return captureLogf(job,
                       "pagebox_nextbox_result %u %u %u {{%d %d} {%d %d}} "
                       "%x {%d %d} {%d %d} {%d %d} {%ld %ld %ld %ld}",
                       copiesIn,
                       copies,
                       rectId,
                       box.x0.raw(),
                       box.y0.raw(),
                       box.x1.raw(),
                       box.y1.raw(),
                       job.usersbg,
                       job.usersbottomleft.x.raw(),
                       job.usersbottomleft.y.raw(),
                       job.usersoffset.dx.raw(),
                       job.usersoffset.dy.raw(),
                       job.usersbox.width.raw(),
                       job.usersbox.height.raw(),
                       job.userstransform.a.raw(),
                       job.userstransform.b.raw(),
                       job.userstransform.c.raw(),
                       job.userstransform.d.raw());
}

MyError pagebox_setmaxbox(CoreJobWS& coreJob)
{
    return captureLog(coreJob, "pagebox_setmaxbox");
}

MyError pagebox_cleartobg(CoreJobWS& coreJob)
{
    return captureLog(coreJob, "pagebox_cleartobg");
}

MyError pagebox_setnewbox(const Rect<OS::Unit>& box, CoreJobWS& coreJob)
{
    JobWS& job = (JobWS&)coreJob;
    return captureLogf(job, "pagebox_setnewbox %ld %ld %ld %ld",
                       (long)box.x0.raw(),
                       (long)box.y0.raw(),
                       (long)box.x1.raw(),
                       (long)box.y1.raw());
}

MyError colour_setrealrgb(uint32_t bbGGRR00, CoreJobWS& job)
{
    return captureLogf(job, "colour_setrealrgb %u", (unsigned)bbGGRR00);
}

uint8_t colour_rgbtopixval(uint32_t bbGGRR00, CoreJobWS& job)
{
    (void)captureLogf(job, "colour_rgbtopixval %u", (unsigned)bbGGRR00);
    return (uint8_t)((bbGGRR00 >> 8) & 0xFFu);
}

void colour_rgbtopixvalwide(uint32_t bbGGRR00,
                            uint32_t& value,
                            uint8_t& bytes,
                            CoreJobWS& job)
{
    (void)captureLogf(job, "colour_rgbtopixvalwide %u", (unsigned)bbGGRR00);

    value = (bbGGRR00 >> 8) & 0xFFFFFFu;
    bytes = 3;
}

MyError plot_draw_start(PlotDrawMode mode, CoreJobWS& job)
{
    return captureLogf(job, "plot_draw_start %u", (unsigned)mode);
}

MyError plot_draw_move(const Draw::Point& point, CoreJobWS& job)
{
    return captureLogf(job, "plot_draw_move %ld %ld",
                       (long)point.x.raw(),
                       (long)point.y.raw());
}

MyError plot_draw_line(const Draw::Point& point, CoreJobWS& job)
{
    return captureLogf(job, "plot_draw_line %ld %ld",
                       (long)point.x.raw(),
                       (long)point.y.raw());
}

MyError plot_draw_bezier(const Draw::Point& control1,
                         const Draw::Point& control2,
                         const Draw::Point& endPoint,
                         CoreJobWS& job)
{
    return captureLogf(job, "plot_draw_bezier %ld %ld %ld %ld %ld %ld",
                       (long)control1.x.raw(),
                       (long)control1.y.raw(),
                       (long)control2.x.raw(),
                       (long)control2.y.raw(),
                       (long)endPoint.x.raw(),
                       (long)endPoint.y.raw());
}

MyError plot_draw_close(CoreJobWS& job)
{
    return captureLog(job, "plot_draw_close");
}

MyError plot_draw_finish(PlotDrawMode mode, CoreJobWS& job)
{
    return captureLogf(job, "plot_draw_finish %u", (unsigned)mode);
}

MyError plot_fillclipbox(CoreJobWS& job)
{
    return captureLog(job, "plot_fillclipbox");
}

MyError draw_boundaryonly(Draw::Path path,
                          const Draw::Matrix* matrix,
                          Draw::Unit flatness,
                          CoreJobWS& job)
{
    MyError err = captureLogf(job, "draw_boundaryonly_begin %ld", (long)flatness.raw());
    if (err != nullptr)
        return err;

    return captureDrawCommon(path, matrix, nullptr, job);
}

MyError draw_interiornobdry(Draw::Path path,
                            uint32_t flags,
                            const Draw::Matrix* matrix,
                            Draw::Unit flatness,
                            CoreJobWS& job)
{
    MyError err = captureLogf(job, "draw_interiornobdry_begin %u %ld",
                              (unsigned)flags,
                              (long)flatness.raw());
    if (err != nullptr)
        return err;

    return captureDrawCommon(path, matrix, nullptr, job);
}

MyError draw_interior(Draw::Path path,
                      uint32_t flags,
                      const Draw::Matrix* matrix,
                      Draw::Unit flatness,
                      CoreJobWS& job)
{
    MyError err = captureLogf(job, "draw_interior_begin %u %ld",
                              (unsigned)flags,
                              (long)flatness.raw());
    if (err != nullptr)
        return err;

    return captureDrawCommon(path, matrix, nullptr, job);
}

MyError draw_interiorwithbdry(Draw::Path path,
                              uint32_t flags,
                              const Draw::Matrix* matrix,
                              Draw::Unit flatness,
                              CoreJobWS& job)
{
    MyError err = captureLogf(job, "draw_interiorwithbdry_begin %u %ld",
                              (unsigned)flags,
                              (long)flatness.raw());
    if (err != nullptr)
        return err;

    return captureDrawCommon(path, matrix, nullptr, job);
}

MyError draw_strokenobdry(Draw::Path path,
                          const Draw::Matrix* matrix,
                          Draw::Unit flatness,
                          Draw::Unit thickness,
                          const Draw::CapJoin* capJoin,
                          const Draw::DashPattern* dash,
                          CoreJobWS& job)
{
    MyError err = captureLogf(job, "draw_strokenobdry_begin %ld %ld",
                              (long)flatness.raw(),
                              (long)thickness.raw());
    if (err != nullptr)
        return err;
    if ((err = captureDrawCapJoin(capJoin, job)) != nullptr)
        return err;

    return captureDrawCommon(path, matrix, dash, job);
}

MyError draw_stroke(Draw::Path path,
                    const Draw::Matrix* matrix,
                    Draw::Unit flatness,
                    Draw::Unit thickness,
                    const Draw::CapJoin* capJoin,
                    const Draw::DashPattern* dash,
                    CoreJobWS& job)
{
    MyError err = captureLogf(job, "draw_stroke_begin %ld %ld",
                              (long)flatness.raw(),
                              (long)thickness.raw());
    if (err != nullptr)
        return err;
    if ((err = captureDrawCapJoin(capJoin, job)) != nullptr)
        return err;

    return captureDrawCommon(path, matrix, dash, job);
}

MyError draw_strokewithbdry(Draw::Path path,
                            const Draw::Matrix* matrix,
                            Draw::Unit flatness,
                            Draw::Unit thickness,
                            const Draw::CapJoin* capJoin,
                            const Draw::DashPattern* dash,
                            CoreJobWS& job)
{
    MyError err = captureLogf(job, "draw_strokewithbdry_begin %ld %ld",
                              (long)flatness.raw(),
                              (long)thickness.raw());
    if (err != nullptr)
        return err;
    if ((err = captureDrawCapJoin(capJoin, job)) != nullptr)
        return err;

    return captureDrawCommon(path, matrix, dash, job);
}

MyError draw_thinstroke(Draw::Path path,
                        const Draw::Matrix* matrix,
                        Draw::Unit flatness,
                        const Draw::DashPattern* dash,
                        CoreJobWS& job)
{
    MyError err = captureLogf(job, "draw_thinstroke_begin %ld", (long)flatness.raw());
    if (err != nullptr)
        return err;

    return captureDrawCommon(path, matrix, dash, job);
}

MyError sprite_put(SpritePlotBlock& block,
                   const Point<OS::Unit>& point,
                   const Sprite::ScaleFactor* scale,
                   CoreJobWS& job)
{
    // Colour capture records the translated sprite bytes and the table pointer
    // presence.  Monochrome capture can be added by generating a second table
    // here and recording both variants; the capture size is not a concern.
    UNUSED(block.colTable);
    char prefix[160];
    snprintf(prefix, sizeof(prefix),
             "sprite_put %u %ld %ld %u",
             (unsigned)block.reason,
             (long)point.x.raw(),
             (long)point.y.raw(),
             (unsigned)block.plotAction);
    OutputBuffer out(job.jobhandle);
    MyError err = out.str(prefix);
    if (err == nullptr)
        err = captureWriteScale(out, scale);
    if (err == nullptr)
        err = out.str(' ');
    if (err == nullptr)
        err = captureWriteSpritePayload(out, block.sprite);
    if (err == nullptr)
        err = captureEndLine(out);
    return err;
}

MyError sprite_mask(SpritePlotBlock& block,
                    const Point<OS::Unit>& point,
                    const Sprite::ScaleFactor* scale,
                    CoreJobWS& job)
{
    char prefix[128];
    snprintf(prefix, sizeof(prefix),
             "sprite_mask %u %ld %ld",
             (unsigned)block.reason,
             (long)point.x.raw(),
             (long)point.y.raw());
    OutputBuffer out(job.jobhandle);
    MyError err = out.str(prefix);
    if (err == nullptr)
        err = captureWriteScale(out, scale);
    if (err == nullptr)
        err = out.str(' ');
    if (err == nullptr)
        err = captureWriteSpritePayload(out, block.sprite);
    if (err == nullptr)
        err = captureEndLine(out);
    return err;
}

MyError sprite_plotmasktransformed(uint32_t reason,
                                   const Sprite::Selector& sprite,
                                   uint32_t flags,
                                   const Rect<OS::Unit>* sourceRect,
                                   Sprite::PlotAction plotAction,
                                   const Draw::Matrix& matrix,
                                   CoreJobWS& job)
{
    char prefix[256];
    snprintf(prefix, sizeof(prefix),
             "sprite_plotmasktransformed_matrix %u %u %u",
             (unsigned)reason,
             (unsigned)flags,
             (unsigned)plotAction);
    OutputBuffer out(job.jobhandle);
    MyError err = out.str(prefix);
    if (err == nullptr)
        err = captureWriteSourceRect(out, sourceRect);
    snprintf(prefix, sizeof(prefix),
             " %ld %ld %ld %ld %ld %ld ",
             (long)matrix.a.raw(),
             (long)matrix.b.raw(),
             (long)matrix.c.raw(),
             (long)matrix.d.raw(),
             (long)matrix.e.raw(),
             (long)matrix.f.raw());
    if (err == nullptr)
        err = out.str(prefix);
    if (err == nullptr)
        err = captureWriteSpritePayload(out, sprite);
    if (err == nullptr)
        err = captureEndLine(out);
    return err;
}

MyError sprite_plotmasktransformed(uint32_t reason,
                                   const Sprite::Selector& sprite,
                                   uint32_t flags,
                                   const Rect<OS::Unit>* sourceRect,
                                   Sprite::PlotAction plotAction,
                                   const Sprite::Coords& coords,
                                   CoreJobWS& job)
{
    char prefix[320];
    snprintf(prefix, sizeof(prefix),
             "sprite_plotmasktransformed_coords %u %u %u",
             (unsigned)reason,
             (unsigned)flags,
             (unsigned)plotAction);
    OutputBuffer out(job.jobhandle);
    MyError err = out.str(prefix);
    if (err == nullptr)
        err = captureWriteSourceRect(out, sourceRect);
    snprintf(prefix, sizeof(prefix),
             " %ld %ld %ld %ld %ld %ld %ld %ld ",
             (long)coords[0].x.raw(),
             (long)coords[0].y.raw(),
             (long)coords[1].x.raw(),
             (long)coords[1].y.raw(),
             (long)coords[2].x.raw(),
             (long)coords[2].y.raw(),
             (long)coords[3].x.raw(),
             (long)coords[3].y.raw());
    if (err == nullptr)
        err = out.str(prefix);
    if (err == nullptr)
        err = captureWriteSpritePayload(out, sprite);
    if (err == nullptr)
        err = captureEndLine(out);
    return err;
}

MyError sprite_plotspritetransformed(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     uint32_t flags,
                                     const Rect<OS::Unit>* sourceRect,
                                     Sprite::PlotAction plotAction,
                                     const Draw::Matrix& matrix,
                                     const ColourTrans::Table* table,
                                     CoreJobWS& job)
{
    // For now replay relies on the sprite palette and normal colour output.
    // Capturing both colour and monochrome translation tables can be added here
    // if we need exact monochrome printer output later.
    UNUSED(table);
    char prefix[256];
    snprintf(prefix, sizeof(prefix),
             "sprite_plotspritetransformed_matrix %u %u %u",
             (unsigned)reason,
             (unsigned)flags,
             (unsigned)plotAction);
    OutputBuffer out(job.jobhandle);
    MyError err = out.str(prefix);
    if (err == nullptr)
        err = captureWriteSourceRect(out, sourceRect);
    snprintf(prefix, sizeof(prefix),
             " %ld %ld %ld %ld %ld %ld ",
             (long)matrix.a.raw(),
             (long)matrix.b.raw(),
             (long)matrix.c.raw(),
             (long)matrix.d.raw(),
             (long)matrix.e.raw(),
             (long)matrix.f.raw());
    if (err == nullptr)
        err = out.str(prefix);
    if (err == nullptr)
        err = captureWriteSpritePayload(out, sprite);
    if (err == nullptr)
        err = captureEndLine(out);
    return err;
}

MyError sprite_plotspritetransformed(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     uint32_t flags,
                                     const Rect<OS::Unit>* sourceRect,
                                     Sprite::PlotAction plotAction,
                                     const Sprite::Coords& coords,
                                     const ColourTrans::Table* table,
                                     CoreJobWS& job)
{
    // See matrix overload: colour capture is the default initial format.
    UNUSED(table);
    char prefix[320];
    snprintf(prefix, sizeof(prefix),
             "sprite_plotspritetransformed_coords %u %u %u",
             (unsigned)reason,
             (unsigned)flags,
             (unsigned)plotAction);
    OutputBuffer out(job.jobhandle);
    MyError err = out.str(prefix);
    if (err == nullptr)
        err = captureWriteSourceRect(out, sourceRect);
    snprintf(prefix, sizeof(prefix),
             " %ld %ld %ld %ld %ld %ld %ld %ld ",
             (long)coords[0].x.raw(),
             (long)coords[0].y.raw(),
             (long)coords[1].x.raw(),
             (long)coords[1].y.raw(),
             (long)coords[2].x.raw(),
             (long)coords[2].y.raw(),
             (long)coords[3].x.raw(),
             (long)coords[3].y.raw());
    if (err == nullptr)
        err = out.str(prefix);
    if (err == nullptr)
        err = captureWriteSpritePayload(out, sprite);
    if (err == nullptr)
        err = captureEndLine(out);
    return err;
}

MyError sprite_plottransformed(TransformedSprite& block, CoreJobWS& job)
{
    const Rect<OS::Unit>* sourceRect = nullptr;
    Rect<OS::Unit> rect;

    if (block.sourceRect != nullptr) {
        rect.x0 = OS::Unit(block.sourceRect->x0);
        rect.y0 = OS::Unit(block.sourceRect->y0);
        rect.x1 = OS::Unit(block.sourceRect->x1);
        rect.y1 = OS::Unit(block.sourceRect->y1);
        sourceRect = &rect;
    }

    if (block.isMaskPlot()) {
        if (block.isParallelogram()) {
            return sprite_plotmasktransformed(block.reason, block.sprite,
                                              block.flags, sourceRect,
                                              block.plotAction, block.coords,
                                              job);
        }

        return sprite_plotmasktransformed(block.reason, block.sprite,
                                          block.flags, sourceRect,
                                          block.plotAction, block.matrix,
                                          job);
    }

    if (block.isParallelogram()) {
        return sprite_plotspritetransformed(block.reason, block.sprite,
                                            block.flags, sourceRect,
                                            block.plotAction, block.coords,
                                            block.colTable, job);
    }

    return sprite_plotspritetransformed(block.reason, block.sprite,
                                        block.flags, sourceRect,
                                        block.plotAction, block.matrix,
                                        block.colTable, job);
}

MyError vdu5_char(uint8_t c, const Point<OS::Unit>& p, CoreJobWS& job)
{
    return captureLogf(job, "vdu5_char %u %ld %ld",
                       (unsigned)c,
                       (long)p.x.raw(),
                       (long)p.y.raw());
}

MyError vdu5_delete(const Point<OS::Unit>& p, CoreJobWS& job)
{
    return captureLogf(job, "vdu5_delete %ld %ld",
                       (long)p.x.raw(),
                       (long)p.y.raw());
}

MyError vdu5_flush(CoreJobWS& job)
{
    return captureLog(job, "vdu5_flush");
}

void vdu5_changed(CoreJobWS& job, uint32_t code)
{
    (void)captureLogf(job, "vdu5_changed %u", (unsigned)code);
}

MyError font_declare(const char* name, DeclareFont_Flag flags, CoreJobWS& job)
{
    char line[512];
    int count = snprintf(line, sizeof(line), "font_declare ");
    if (count < 0)
        return nullptr;

    size_t out = (size_t)count;
    captureQuoteString(name != nullptr ? name : "<null>", line, out, sizeof(line));
    if (out + 1 < sizeof(line))
        line[out++] = ' ';
    if (out < sizeof(line)) {
        int flagsCount = snprintf(line + out, sizeof(line) - out, "%u", (unsigned)flags);
        if (flagsCount > 0)
            out += (size_t)flagsCount;
    }
    if (out >= sizeof(line))
        out = sizeof(line) - 1;
    line[out] = '\0';

    MyError err = captureLog(job, line);
    if (err == nullptr)
        err = captureMakePSFont(job, name, flags);
    return err;
}

MyError font_losefont(FontHandle handle, CoreJobWS& job)
{
    return captureLogf(job, "font_losefont %u", (unsigned)handle);
}

void font_fontslost(CoreJobWS& job)
{
    (void)captureLog(job, "font_fontslost");
}

MyError font_savecolours(CoreJobWS& job)
{
    return captureLog(job, "font_savecolours");
}

MyError font_restorecolours(CoreWS& ws)
{
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLog(job, "font_restorecolours");
}

MyError font_stringstart(uint32_t* max_chars_minus1,
                                 uint32_t* passes,
                                 CoreJobWS& job)
{
    if (max_chars_minus1 != nullptr)
        *max_chars_minus1 = 0xFFFFu;
    if (passes != nullptr)
        *passes = 1;
    return captureLog(job, "font_stringstart");
}

MyError font_stringend(CoreJobWS& job)
{
    return captureLog(job, "font_stringend");
}

MyError font_passstart(uint32_t pass, CoreJobWS& job)
{
    return captureLogf(job, "font_passstart %u", (unsigned)pass);
}

MyError font_passend(uint32_t pass, CoreJobWS& job)
{
    return captureLogf(job, "font_passend %u", (unsigned)pass);
}

MyError font_paintchunk(const uint8_t* chunk,
                                const Point<OS::Millipoint>& position,
                                uint32_t length,
                                uint32_t pass,
                                CoreJobWS& job)
{
    MyError err = captureLogFontState(job);
    if (err != nullptr)
        return err;

    static char line[768];

    int count = snprintf(line, sizeof(line),
                         "font_paintchunk %u %ld %ld %u '",
                         (unsigned)length,
                         (long)position.x.raw(),
                         (long)position.y.raw(),
                         (unsigned)pass);
    if (count < 0)
        return nullptr;

    size_t out = (size_t)count;
    for (uint32_t i = 0; i < length && chunk != nullptr && out + 2 < sizeof(line); i++) {
        uint8_t ch = chunk[i];
        if (ch == '\\' || ch == '\'') {
            line[out++] = '\\';
            line[out++] = (char)ch;
        } else if (ch >= 32 && ch < 127) {
            line[out++] = (char)ch;
        } else if (out + 4 < sizeof(line)) {
            static const char hex[] = "0123456789abcdef";
            line[out++] = '\\';
            line[out++] = 'x';
            line[out++] = hex[ch >> 4];
            line[out++] = hex[ch & 0x0fu];
        }
    }

    if (out + 2 >= sizeof(line))
        out = sizeof(line) - 2;
    line[out++] = '\'';
    line[out] = '\0';
    return captureLog(job, line);
}

MyError font_bg(uint32_t gcol, CoreJobWS& job)
{
    return captureLogf(job, "font_bg %u", (unsigned)gcol);
}

MyError font_fg(uint32_t gcol, CoreJobWS& job)
{
    return captureLogf(job, "font_fg %u", (unsigned)gcol);
}

MyError font_absbg(uint32_t bbGGRR00, CoreJobWS& job)
{
    return captureLogf(job, "font_absbg %u", (unsigned)bbGGRR00);
}

MyError font_absfg(uint32_t bbGGRR00, CoreJobWS& job)
{
    return captureLogf(job, "font_absfg %u", (unsigned)bbGGRR00);
}

MyError font_coloffset(int32_t offset, CoreJobWS& job)
{
    return captureLogf(job, "font_coloffset %ld", (long)offset);
}

MyError jpeg_ctrans_handle(ColourTrans::Table32K& outTableDescriptor,
                           CoreJobWS& job)
{
    UNUSED(outTableDescriptor);
    return captureLogf(job, "jpeg_ctrans_handle");
}

MyError jpeg_plotscaled(const uint8_t* jpeg,
                        uint32_t length,
                        uint32_t flags,
                        OS::Unit x,
                        OS::Unit y,
                        const Sprite::ScaleFactor* scale,
                        CoreJobWS& coreJob)
{
    MyError err;
    JobWS& job = toJobWS(coreJob);

    char prefix[160];
    uint32_t mulX = scale != nullptr ? scale->multiplierX : 1;
    uint32_t mulY = scale != nullptr ? scale->multiplierY : 1;
    uint32_t divX = scale != nullptr ? scale->divisorX : 1;
    uint32_t divY = scale != nullptr ? scale->divisorY : 1;
    snprintf(prefix, sizeof(prefix),
             "jpeg_plotscaled %ld %ld %u %u %u %u %u ",
             (long)x.raw(),
             (long)y.raw(),
             (unsigned)flags,
             (unsigned)mulX,
             (unsigned)mulY,
             (unsigned)divX,
             (unsigned)divY);
    OutputBuffer out(job.jobhandle);

    err = out.str(prefix);
    if (err == nullptr)
        err = captureWriteQuotedBytes(out, jpeg, length);
    if (err == nullptr)
        err = captureEndLine(out);
    return err;
}

MyError jpeg_plottransformed(const uint8_t* jpeg,
                             uint32_t length,
                             const Draw::Matrix& matrix,
                             CoreJobWS& coreJob)
{
    MyError err;
    JobWS& job = toJobWS(coreJob);

    char prefix[192];
    snprintf(prefix, sizeof(prefix),
             "jpeg_plottransformed_matrix %ld %ld %ld %ld %ld %ld ",
             (long)matrix.a.raw(),
             (long)matrix.b.raw(),
             (long)matrix.c.raw(),
             (long)matrix.d.raw(),
             (long)matrix.e.raw(),
             (long)matrix.f.raw());
    OutputBuffer out(job.jobhandle);

    err = out.str(prefix);
    if (err == nullptr)
        err = captureWriteQuotedBytes(out, jpeg, length);
    if (err == nullptr)
        err = captureEndLine(out);
    return err;
}

MyError jpeg_plottransformed(const uint8_t* jpeg,
                             uint32_t length,
                             const Sprite::Coords& coords,
                             CoreJobWS& job)
{
    char prefix[256];
    snprintf(prefix, sizeof(prefix),
             "jpeg_plottransformed_coords %ld %ld %ld %ld %ld %ld %ld %ld ",
             (long)coords[0].x.raw(),
             (long)coords[0].y.raw(),
             (long)coords[1].x.raw(),
             (long)coords[1].y.raw(),
             (long)coords[2].x.raw(),
             (long)coords[2].y.raw(),
             (long)coords[3].x.raw(),
             (long)coords[3].y.raw());
    OutputBuffer out(job.jobhandle);
    MyError err = out.str(prefix);
    if (err == nullptr)
        err = captureWriteQuotedBytes(out, jpeg, length);
    if (err == nullptr)
        err = captureEndLine(out);
    return err;
}

MyError screendump_dump(int32_t handle)
{
    return nullptr;
}

MyError picture_insert(FileHandle insertFrom,
                       const Draw::Path* clipPath,
                       const Point<OS::Unit>& bottomLeft,
                       const Point<OS::Unit>& bottomRight,
                       const Point<OS::Unit>& topLeft)
{
    CoreWS& ws = CoreWS::instance();
    JobWS& job = *(JobWS*)ws.currentJob();

    return captureLogf(job, "picture_insert {%ld %ld} {%ld %ld} {%ld %ld}",
                       bottomLeft.x.raw(), bottomLeft.y.raw(),
                       bottomRight.x.raw(), bottomRight.y.raw(),
                       topLeft.x.raw(), topLeft.y.raw());
}

MyError miscop_decode(uint32_t reason,
                              OS::Regs& args,
                              CoreWS& ws)
{
    JobWS* job = (JobWS*)ws.currentJob();
    if (!job)
        return nullptr;

    return captureLogf(*job, "miscop_decode %u %d %d %d %d %d %d %d",
                       (unsigned)reason,
                       (int)args[1], (int)args[2], (int)args[3],
                       (int)args[4], (int)args[5], (int)args[6],
                       (int)args[7]);
}
