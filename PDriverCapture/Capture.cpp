#include "Core/PDriver.h"

#include "GlobalWS.h"
#include "JobWS.h"
#include "PDriverCapture.h"
#include "cmhg.h"

#include "Core/Device.h"
#include "Core/Job.h"
#include "Core/UserRectangle.h"
#include "Core/Workspace.h"

#include "RLibX/OSGBPB.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

PDriverWS* PDriverWS::s_instance = nullptr;

PDriverWS& PDriverWS::instance()
{
    if (s_instance == nullptr)
        s_instance = new PDriverWS;

    return *s_instance;
}

static MyError captureWrite(const CoreJobWS& job, const char* text)
{
    if (text == nullptr)
        return nullptr;

    uint32_t unwritten = 0;
    return OSGBPB::xwrite(job.jobhandle, text, (uint32_t)strlen(text), unwritten);
}

static MyError captureLogv(const CoreJobWS& job, const char* format, va_list args)
{
    debugLog("captureLogv file:%u fmt:'%s'", job.jobhandle, format);
    // TODO(capture-replay): move to a structured trace format with a sidecar
    // asset index. Sprite/JPEG/Image operations need stable asset IDs, not
    // just scalar arguments.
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

static MyError captureLog(const CoreJobWS& job, const char* name)
{
    return captureLogf(job, "%s", name);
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
                                   Module_Title, pixelResX, pixelResY, 0);

    ws.pageSize.size.width = 594960;
    ws.pageSize.size.height = 841920;
    ws.pageSize.rect.x0 = 17280;
    ws.pageSize.rect.y0 = 36000;
    ws.pageSize.rect.x1 = 577680;
    ws.pageSize.rect.y1 = 805920;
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

MyError configure_setdriver(const CoreSetDriverArgs& args, CoreWS& ws)
{
    JobWS* job = (JobWS*)ws.currentJob();
    if (!job)
        return nullptr;

    return captureLogf(*job, "configure_setdriver %u %u %u %u %u",
                       args.r1, args.r2, args.r3, args.r4, args.r5);
}

CoreJobWS* managejob_allocate(FileHandle file, bool illustration, CoreWS& ws)
{
    JobWS* job = new JobWS(file, illustration, ws);

    if (job)
        captureLog(*job, "managejob_allocate - success");

    return job;
}

void managejob_destroy(CoreJobWS* job)
{
    captureLog(*job, "managejob_destroy");

    delete job;
}

MyError managejob_init(const char* title,
                               CoreJobWS& job,
                               CoreWS& ws)
{
    UNUSED(title);
    return captureLog(job, "managejob_init");
}

MyError managejob_finalise(CoreJobWS* job,
                                   CoreWS& ws)
{
    return captureLog(*job, "managejob_finalise");
}

MyError managejob_suspend(CoreJobWS* job,
                                  CoreWS& ws)
{
    return captureLog(*job, "managejob_suspend");
}

MyError managejob_resume(CoreJobWS* job,
                         CoreWS& ws)
{
    return captureLog(*job, "managejob_resume");
}

MyError managejob_abort(CoreJobWS* job,
                                CoreWS& ws)
{
    return captureLog(*job, "managejob_abort");
}

MyError pagebox_setup(int32_t copies,
                              uint32_t page_sequence,
                              const char* page_number,
                              CoreJobWS& coreJob)
{
    UNUSED(page_number);

    JobWS& job = (JobWS&)coreJob;

    job.m_currentRect = job.rectlist.head();

    return captureLogf(job, "pagebox_setup %ld %u",
                       (long)copies,
                       (unsigned)page_sequence);
}

MyError pagebox_nextbox(uint32_t& copies,
                        uint32_t& rectId,
                        Rect<OS::Unit>& box,
                        CoreJobWS& coreJob)
{
    JobWS& job = (JobWS&)coreJob;

    MyError err = captureLogf(job, "pagebox_nextbox %u", (unsigned)copies);
    if (err != nullptr)
        return err;

    UserRectangle* rect = job.m_currentRect;
    if (rect == nullptr) {
        copies = 0;
        return nullptr;
    }

    job.m_currentRect = rect->next();

    job.usersbg = rect->rectanglebg;
    job.usersbottomleft = rect->rectbottomleft;
    job.userstransform = rect->recttransform;
    job.usersoffset = rect->rectoffset;
    job.usersbox = rect->rectbox;

    rectId = rect->rectangleid;
    box = Rect<OS::Unit>(Offset<OS::Unit>(0, 0), rect->rectbox);

    return nullptr;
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
                            uint32_t* value_out,
                            uint32_t* bytes_out,
                            CoreJobWS& job)
{
    (void)captureLogf(job, "colour_rgbtopixvalwide %u", (unsigned)bbGGRR00);

    if (value_out != nullptr)
        *value_out = (bbGGRR00 >> 8) & 0xFFFFFFu;
    if (bytes_out != nullptr)
        *bytes_out = 3;
}

#define CAPTURE_STUB_PLOT(NAME) \
MyError NAME(const Point<OS::Unit>& p0, \
             const Point<OS::Unit>& p1, \
             const Point<OS::Unit>& p2, \
             CoreWS& ws) \
{ \
    JobWS& job = *(JobWS*)ws.currentJob(); \
    return captureLogf(job, #NAME " %ld %ld %ld %ld %ld %ld", \
                       (long)p0.x.raw(), (long)p0.y.raw(), \
                       (long)p1.x.raw(), (long)p1.y.raw(), \
                       (long)p2.x.raw(), (long)p2.y.raw()); \
}

CAPTURE_STUB_PLOT(plot_linebothends)
CAPTURE_STUB_PLOT(plot_linestartonly)
CAPTURE_STUB_PLOT(plot_lineendonly)
CAPTURE_STUB_PLOT(plot_linenoends)
CAPTURE_STUB_PLOT(plot_line)

#if defined(RealDottedLines) && RealDottedLines
CAPTURE_STUB_PLOT(plot_dottedbothends)
CAPTURE_STUB_PLOT(plot_dottedstartonly)
CAPTURE_STUB_PLOT(plot_dottedendonly)
CAPTURE_STUB_PLOT(plot_dottednoends)
CAPTURE_STUB_PLOT(plot_dotted)
#endif

CAPTURE_STUB_PLOT(plot_point)
CAPTURE_STUB_PLOT(plot_triangle)
CAPTURE_STUB_PLOT(plot_rectangle)
CAPTURE_STUB_PLOT(plot_parallelogram)
CAPTURE_STUB_PLOT(plot_strokecircle)
CAPTURE_STUB_PLOT(plot_fillcircle)
CAPTURE_STUB_PLOT(plot_strokearc)
CAPTURE_STUB_PLOT(plot_fillchord)
CAPTURE_STUB_PLOT(plot_fillsector)
CAPTURE_STUB_PLOT(plot_strokeellipse)
CAPTURE_STUB_PLOT(plot_fillellipse)

MyError plot_fillclipbox(CoreWS& ws)
{
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLog(job, "plot_fillclipbox");
}

MyError draw_boundaryonly(Draw::Path path,
                          const Draw::Matrix* matrix,
                          Draw::Unit flatness,
                          CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLogf(job, "draw_boundaryonly %ld", (long)flatness.raw());
}

MyError draw_interiornobdry(Draw::Path path,
                            uint32_t flags,
                            const Draw::Matrix* matrix,
                            Draw::Unit flatness,
                            CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLogf(job, "draw_interiornobdry %u %ld",
                       (unsigned)flags,
                       (long)flatness.raw());
}

MyError draw_interior(Draw::Path path,
                      uint32_t flags,
                      const Draw::Matrix* matrix,
                      Draw::Unit flatness,
                      CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLogf(job, "draw_interior %u %ld",
                       (unsigned)flags,
                       (long)flatness.raw());
}

MyError draw_interiorwithbdry(Draw::Path path,
                              uint32_t flags,
                              const Draw::Matrix* matrix,
                              Draw::Unit flatness,
                              CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLogf(job, "draw_interiorwithbdry %u %ld",
                       (unsigned)flags,
                       (long)flatness.raw());
}

MyError draw_strokenobdry(Draw::Path path,
                          const Draw::Matrix* matrix,
                          Draw::Unit flatness,
                          Draw::Unit thickness,
                          const Draw::CapJoin* capJoin,
                          const Draw::DashPattern* dash,
                          CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    UNUSED(capJoin);
    UNUSED(dash);
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLogf(job, "draw_strokenobdry %ld %ld",
                       (long)flatness.raw(),
                       (long)thickness.raw());
}

MyError draw_stroke(Draw::Path path,
                    const Draw::Matrix* matrix,
                    Draw::Unit flatness,
                    Draw::Unit thickness,
                    const Draw::CapJoin* capJoin,
                    const Draw::DashPattern* dash,
                    CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    UNUSED(capJoin);
    UNUSED(dash);
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLogf(job, "draw_stroke %ld %ld",
                       (long)flatness.raw(),
                       (long)thickness.raw());
}

MyError draw_strokewithbdry(Draw::Path path,
                            const Draw::Matrix* matrix,
                            Draw::Unit flatness,
                            Draw::Unit thickness,
                            const Draw::CapJoin* capJoin,
                            const Draw::DashPattern* dash,
                            CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    UNUSED(capJoin);
    UNUSED(dash);
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLogf(job, "draw_strokewithbdry %ld %ld",
                       (long)flatness.raw(),
                       (long)thickness.raw());
}

MyError draw_thinstroke(Draw::Path path,
                        const Draw::Matrix* matrix,
                        Draw::Unit flatness,
                        const Draw::DashPattern* dash,
                        CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    UNUSED(dash);
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLogf(job, "draw_thinstroke %ld", (long)flatness.raw());
}

MyError sprite_put(uint32_t reason,
                   const Sprite::Selector& sprite,
                   const Point<OS::Unit>& point,
                   OS::GCOLAction gcolAction,
                   const Sprite::ScaleFactor* scale,
                   const ColourTrans::Block* table,
                   CoreWS& ws)
{
    // TODO(capture-replay): serialise referenced sprite content to disk
    // (including mask/palette/metadata) and log an asset reference here.
    UNUSED(sprite);
    UNUSED(scale);
    UNUSED(table);
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLogf(job, "sprite_put %u %ld %ld %u",
                       (unsigned)reason,
                       (long)point.x.raw(),
                       (long)point.y.raw(),
                       (unsigned)gcolAction);
}

MyError sprite_mask(uint32_t reason,
                    const Sprite::Selector& sprite,
                    const Point<OS::Unit>& point,
                    const Sprite::ScaleFactor* scale,
                    CoreWS& ws)
{
    // TODO(capture-replay): serialise referenced sprite content to disk
    // (including mask/palette/metadata) and log an asset reference here.
    UNUSED(sprite);
    UNUSED(scale);
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLogf(job, "sprite_mask %u %ld %ld",
                       (unsigned)reason,
                       (long)point.x.raw(),
                       (long)point.y.raw());
}

MyError sprite_plotmasktransformed(uint32_t reason,
                                   const Sprite::Selector& sprite,
                                   uint32_t flags,
                                   const Rect<OS::Unit>* sourceRect,
                                   uint32_t gcolAction,
                                   const Draw::Matrix& matrix,
                                   CoreWS& ws)
{
    // TODO(capture-replay): preserve source-rect + transform data with asset
    // IDs so replay can reconstruct exact sprite SWI query behaviour.
    UNUSED(sprite);
    UNUSED(sourceRect);
    UNUSED(matrix);
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLogf(job, "sprite_plotmasktransformed %u %u %u",
                       (unsigned)reason,
                       (unsigned)flags,
                       (unsigned)gcolAction);
}

MyError sprite_plotmasktransformed(uint32_t reason,
                                   const Sprite::Selector& sprite,
                                   uint32_t flags,
                                   const Rect<OS::Unit>* sourceRect,
                                   uint32_t gcolAction,
                                   const Sprite::Coords& coords,
                                   CoreWS& ws)
{
    // TODO(capture-replay): preserve source-rect + transform data with asset
    // IDs so replay can reconstruct exact sprite SWI query behaviour.
    UNUSED(sprite);
    UNUSED(sourceRect);
    UNUSED(coords);
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLogf(job, "sprite_plotmasktransformed %u %u %u",
                       (unsigned)reason,
                       (unsigned)flags,
                       (unsigned)gcolAction);
}

MyError sprite_plotspritetransformed(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     uint32_t flags,
                                     const Rect<OS::Unit>* sourceRect,
                                     uint32_t gcolAction,
                                     const Draw::Matrix& matrix,
                                     const ColourTrans::Block* table,
                                     CoreWS& ws)
{
    // TODO(capture-replay): preserve source-rect + transform data with asset
    // IDs so replay can reconstruct exact sprite SWI query behaviour.
    UNUSED(sprite);
    UNUSED(sourceRect);
    UNUSED(matrix);
    UNUSED(table);
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLogf(job, "sprite_plotspritetransformed %u %u %u",
                       (unsigned)reason,
                       (unsigned)flags,
                       (unsigned)gcolAction);
}

MyError sprite_plotspritetransformed(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     uint32_t flags,
                                     const Rect<OS::Unit>* sourceRect,
                                     uint32_t gcolAction,
                                     const Sprite::Coords& coords,
                                     const ColourTrans::Block* table,
                                     CoreWS& ws)
{
    // TODO(capture-replay): preserve source-rect + transform data with asset
    // IDs so replay can reconstruct exact sprite SWI query behaviour.
    UNUSED(sprite);
    UNUSED(sourceRect);
    UNUSED(coords);
    UNUSED(table);
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLogf(job, "sprite_plotspritetransformed %u %u %u",
                       (unsigned)reason,
                       (unsigned)flags,
                       (unsigned)gcolAction);
}

MyError vdu5_char(uint8_t ch, Point<OS::Unit> p, CoreWS& ws)
{
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLogf(job, "vdu5_char %u %ld %ld",
                       (unsigned)ch,
                       (long)p.x.raw(),
                       (long)p.y.raw());
}

MyError vdu5_delete(Point<OS::Unit> p, CoreWS& ws)
{
    JobWS& job = *(JobWS*)ws.currentJob();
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

MyError font_declare(const char* name, uint32_t flags, CoreJobWS& job)
{
    UNUSED(name);
    return captureLogf(job, "font_declare '%s' %u", name ? name : "<null>", (unsigned)flags);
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
    UNUSED(chunk);
    return captureLogf(job, "font_paintchunk %u %ld %ld %u",
                       (unsigned)length,
                       (long)position.x.raw(),
                       (long)position.y.raw(),
                       (unsigned)pass);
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

MyError jpeg_ctrans_handle(ColourTrans::Block& outTableDescriptor,
                           CoreWS& ws)
{
    JobWS& job = *(JobWS*)ws.currentJob();
    UNUSED(outTableDescriptor);
    return captureLogf(job, "jpeg_ctrans_handle");
}

MyError jpeg_plotscaled(const uint8_t* jpeg,
                        uint32_t length,
                        uint32_t flags,
                        OS::Unit x,
                        OS::Unit y,
                        const Sprite::ScaleFactor* scale,
                        CoreWS& ws)
{
    // TODO(capture-replay): write JPEG bytes to disk and log a content ID.
    // Replay should load by ID rather than passing synthetic buffers.
    UNUSED(jpeg);
    UNUSED(scale);
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLogf(job, "jpeg_plotscaled %ld %ld %u %u",
                       (long)x.raw(),
                       (long)y.raw(),
                       (unsigned)length,
                       (unsigned)flags);
}

MyError jpeg_plottransformed(const uint8_t* jpeg,
                             uint32_t length,
                             const Draw::Matrix& matrix,
                             CoreWS& ws)
{
    // TODO(capture-replay): write JPEG bytes to disk and log a content ID.
    // Replay should load by ID rather than passing synthetic buffers.
    UNUSED(jpeg);
    UNUSED(matrix);
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLogf(job, "jpeg_plottransformed %u %u",
                       0u,
                       (unsigned)length);
}

MyError jpeg_plottransformed(const uint8_t* jpeg,
                             uint32_t length,
                             const Sprite::Coords& coords,
                             CoreWS& ws)
{
    // TODO(capture-replay): write JPEG bytes to disk and log a content ID.
    // Replay should load by ID rather than passing synthetic buffers.
    UNUSED(jpeg);
    UNUSED(coords);
    JobWS& job = *(JobWS*)ws.currentJob();
    return captureLogf(job, "jpeg_plottransformed %u %u",
                       0u,
                       (unsigned)length);
}

MyError screendump_dump(int32_t handle)
{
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
                              _kernel_swi_regs* args,
                              CoreWS& ws)
{
    JobWS* job = (JobWS*)ws.currentJob();
    if (!job)
        return nullptr;

    return captureLogf(*job, "miscop_decode %u %d %d %d %d %d %d %d",
                       (unsigned)reason,
                       (int)args->r[1], (int)args->r[2], (int)args->r[3],
                       (int)args->r[4], (int)args->r[5], (int)args->r[6],
                       (int)args->r[7]);
}
