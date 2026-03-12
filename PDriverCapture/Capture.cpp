#include "Core/PDriver.h"

#include "JobWS.h"
#include "PDriverCapture.h"

#include "Core/Device.h"
#include "Core/Job.h"
#include "Core/UserRectangle.h"
#include "Core/Workspace.h"

#include "RLib/OSGBPB.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static CoreWS* g_captureWs = nullptr;
static const char kCapturePrinterName[] = "PDriverCapture";

static _kernel_oserror* captureWrite(const CoreWS& ws, const char* text)
{
    if (text == nullptr || ws.currenthandle == 0u)
        return nullptr;

    uint32_t unwritten = 0;
    return OSGBPB::xwrite(ws.currenthandle, text, (int)strlen(text), unwritten);
}

static _kernel_oserror* captureLogv(const CoreWS& ws, const char* format, va_list args)
{
    // TODO(capture-replay): move to a structured trace format with a sidecar
    // asset index. Sprite/JPEG/Image operations need stable asset IDs, not
    // just scalar arguments.
    char line[320];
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

    _kernel_oserror* err = captureWrite(ws, line);
    return err;
}

static _kernel_oserror* captureLogf(const CoreWS& ws, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    _kernel_oserror* err = captureLogv(ws, format, args);
    va_end(args);
    return err;
}

static _kernel_oserror* captureLog(const CoreWS& ws, const char* name)
{
    return captureLogf(ws, "%s", name);
}

static _kernel_oserror* captureLogGlobalf(const char* format, ...)
{
    if (g_captureWs == nullptr)
        return nullptr;

    va_list args;
    va_start(args, format);
    _kernel_oserror* err = captureLogv(*g_captureWs, format, args);
    va_end(args);
    return err;
}

static _kernel_oserror* captureLogGlobal(const char* name)
{
    if (g_captureWs == nullptr)
        return nullptr;

    return captureLog(*g_captureWs, name);
}

_kernel_oserror* configure_init(CoreWS& ws)
{
    g_captureWs = &ws;

    ws.globalInfo.pixelResX = 180;
    ws.globalInfo.pixelResY = 180;
    ws.globalInfo.features = (PDriverInfo::Features)
        (PDriverInfo::Colour_Colour |
         PDriverInfo::Plotting_TransformedSprites |
         PDriverInfo::Plotting_TransformedFonts |
         PDriverInfo::Plotting_DrawPageFlags |
         PDriverInfo::Features_ScreenDumps |
         PDriverInfo::Features_ArbitraryTransforms |
         PDriverInfo::Features_InsertIllustration |
         PDriverInfo::Features_MiscOp |
         PDriverInfo::Features_SetDevice |
         PDriverInfo::Features_DeclareFont);
    ws.globalInfo.printerName = kCapturePrinterName;
    ws.globalInfo.nameLength = (uint32_t)sizeof(kCapturePrinterName);
    ws.globalInfo.htoneResX = ws.globalInfo.pixelResX;
    ws.globalInfo.htoneResY = ws.globalInfo.pixelResY;
    ws.globalInfo.printer = nullptr;

    ws.pageSize.width = 594960;
    ws.pageSize.height = 841920;
    ws.pageSize.leftX = 17280;
    ws.pageSize.bottomY = 36000;
    ws.pageSize.rightX = 577680;
    ws.pageSize.topY = 805920;

    return captureLog(ws, "configure_init");
}

void configure_finalise(CoreWS& ws)
{
    (void)captureLog(ws, "configure_finalise");

    if (g_captureWs == &ws)
        g_captureWs = nullptr;
}

_kernel_oserror* configure_vetinfo(int* regs)
{
    if (regs == nullptr)
        return captureLogGlobal("configure_vetinfo");

    return captureLogGlobalf("configure_vetinfo %d %d %d %d %d %d %d",
                             regs[0], regs[1], regs[2],
                             regs[3], regs[4], regs[5], regs[6]);
}

_kernel_oserror* configure_makeerror(uint32_t mask,
                                    uint32_t value,
                                    uint32_t features,
                                    CoreWS& ws)
{
    return captureLogf(ws,
                       "configure_makeerror %u %u %u",
                       (unsigned)mask,
                       (unsigned)value,
                       (unsigned)features);
}

_kernel_oserror* configure_setprinter(CoreWS& ws)
{
    return captureLog(ws, "configure_setprinter");
}

_kernel_oserror* configure_setdriver(const CoreSetDriverArgs* args,
                                    CoreWS& ws)
{
    if (args == nullptr)
        return captureLog(ws, "configure_setdriver");

    return captureLogf(ws, "configure_setdriver %u %u %u %u %u",
                       (unsigned)args->r1,
                       (unsigned)args->r2,
                       (unsigned)args->r3,
                       (unsigned)args->r4,
                       (unsigned)args->r5);
}

_kernel_oserror* managejob_allocate(const CoreWS& ws,
                                   CoreJobWS*& job_ws_out)
{
    _kernel_oserror* err = captureLog(ws, "managejob_allocate");
    if (err != nullptr)
        return err;


    void* block = nullptr;
    err = rma_claim(sizeof(JobWS), block);
    if (err != nullptr)
        return err;

    memset(block, 0, sizeof(JobWS));
    job_ws_out = (CoreJobWS*)block;
    return nullptr;
}

_kernel_oserror* managejob_destroy(CoreJobWS* job_ws)
{
    if (job_ws == nullptr)
        return nullptr;

    return rma_free(job_ws);
}

_kernel_oserror* managejob_init(const char* title,
                               CoreJobWS& jobWS,
                               CoreWS& ws)
{
    UNUSED(title);
    UNUSED(jobWS);
    return captureLog(ws, "managejob_init");
}

_kernel_oserror* managejob_finalise(CoreJobWS* job_ws,
                                   CoreWS& ws)
{
    UNUSED(job_ws);
    return captureLog(ws, "managejob_finalise");
}

_kernel_oserror* managejob_suspend(CoreJobWS* job_ws,
                                  CoreWS& ws)
{
    UNUSED(job_ws);
    return captureLog(ws, "managejob_suspend");
}

void managejob_resume(CoreJobWS* job_ws,
                      CoreWS& ws)
{
    UNUSED(job_ws);
    (void)captureLog(ws, "managejob_resume");
}

_kernel_oserror* managejob_abort(CoreJobWS* job_ws,
                                CoreWS& ws)
{
    UNUSED(job_ws);
    return captureLog(ws, "managejob_abort");
}

_kernel_oserror* pagebox_setup(int32_t copies,
                              uint32_t page_sequence,
                              const char* page_number,
                              CoreWS& ws)
{
    UNUSED(page_number);

    JobWS* jobWs = (JobWS*)ws.currentws;
    if (jobWs != nullptr)
        jobWs->m_currentRect = ws.currentws->rectlist.head();

    return captureLogf(ws, "pagebox_setup %ld %u",
                       (long)copies,
                       (unsigned)page_sequence);
}

_kernel_oserror* pagebox_nextbox(int32_t copies_in,
                                int32_t* copies_out,
                                uint32_t* rect_id_out,
                                int32_t* left_out,
                                int32_t* bottom_out,
                                int32_t* right_out,
                                int32_t* top_out,
                                CoreWS& ws)
{
    _kernel_oserror* err = captureLogf(ws, "pagebox_nextbox %ld", (long)copies_in);
    if (err != nullptr)
        return err;

    JobWS* jobWs = (JobWS*)ws.currentws;
    UserRectangle* rect = (jobWs != nullptr) ? jobWs->m_currentRect : nullptr;
    if (rect == nullptr) {
        if (copies_out != nullptr)
            *copies_out = 0;

        return nullptr;
    }

    jobWs->m_currentRect = rect->next();

    if (copies_out != nullptr)
        *copies_out = copies_in;
    if (rect_id_out != nullptr)
        *rect_id_out = rect->rectangleid;
    if (left_out != nullptr)
        *left_out = 0;
    if (bottom_out != nullptr)
        *bottom_out = 0;
    if (right_out != nullptr)
        *right_out = rect->rectbox[0];
    if (top_out != nullptr)
        *top_out = rect->rectbox[1];

    return nullptr;
}

_kernel_oserror* pagebox_setmaxbox(CoreWS& ws)
{
    return captureLog(ws, "pagebox_setmaxbox");
}

_kernel_oserror* pagebox_cleartobg(CoreWS& ws)
{
    return captureLog(ws, "pagebox_cleartobg");
}

_kernel_oserror* pagebox_setnewbox(int32_t left,
                                  int32_t bottom,
                                  int32_t right,
                                  int32_t top,
                                  CoreWS& ws)
{
    return captureLogf(ws, "pagebox_setnewbox %ld %ld %ld %ld",
                       (long)left, (long)bottom, (long)right, (long)top);
}

_kernel_oserror* colour_setrealrgb(uint32_t bbGGRR00, CoreWS& ws)
{
    return captureLogf(ws, "colour_setrealrgb %u", (unsigned)bbGGRR00);
}

uint8_t colour_rgbtopixval(uint32_t bbGGRR00, CoreWS& ws)
{
    (void)captureLogf(ws, "colour_rgbtopixval %u", (unsigned)bbGGRR00);
    return (uint8_t)((bbGGRR00 >> 8) & 0xFFu);
}

void colour_rgbtopixvalwide(uint32_t bbGGRR00,
                            uint32_t* value_out,
                            uint32_t* bytes_out,
                            CoreWS& ws)
{
    (void)captureLogf(ws, "colour_rgbtopixvalwide %u", (unsigned)bbGGRR00);

    if (value_out != nullptr)
        *value_out = (bbGGRR00 >> 8) & 0xFFFFFFu;
    if (bytes_out != nullptr)
        *bytes_out = 3;
}

#define CAPTURE_STUB_PLOT(NAME) \
_kernel_oserror* NAME(int32_t x2, int32_t y2, \
                     int32_t x1, int32_t y1, \
                     int32_t x0, int32_t y0, \
                     CoreWS& ws) \
{ \
    return captureLogf(ws, #NAME " %ld %ld %ld %ld %ld %ld", \
                       (long)x2, (long)y2, (long)x1, (long)y1, \
                       (long)x0, (long)y0); \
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

_kernel_oserror* plot_fillclipbox(CoreWS& ws)
{
    return captureLog(ws, "plot_fillclipbox");
}

_kernel_oserror* draw_boundaryonly(const uint8_t* path,
                                  const Draw::Matrix* matrix,
                                  int32_t flatness,
                                  CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    return captureLogf(ws, "draw_boundaryonly %ld", (long)flatness);
}

_kernel_oserror* draw_interiornobdry(const uint8_t* path,
                                    uint32_t flags,
                                    const Draw::Matrix* matrix,
                                    int32_t flatness,
                                    CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    return captureLogf(ws, "draw_interiornobdry %u %ld",
                       (unsigned)flags,
                       (long)flatness);
}

_kernel_oserror* draw_interior(const uint8_t* path,
                              uint32_t flags,
                              const Draw::Matrix* matrix,
                              int32_t flatness,
                              CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    return captureLogf(ws, "draw_interior %u %ld",
                       (unsigned)flags,
                       (long)flatness);
}

_kernel_oserror* draw_interiorwithbdry(const uint8_t* path,
                                      uint32_t flags,
                                      const Draw::Matrix* matrix,
                                      int32_t flatness,
                                      CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    return captureLogf(ws, "draw_interiorwithbdry %u %ld",
                       (unsigned)flags,
                       (long)flatness);
}

_kernel_oserror* draw_strokenobdry(const uint8_t* path,
                                  const Draw::Matrix* matrix,
                                  int32_t flatness,
                                  int32_t thickness,
                                  const uint32_t* cap_join,
                                  const uint32_t* dash,
                                  CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    UNUSED(cap_join);
    UNUSED(dash);
    return captureLogf(ws, "draw_strokenobdry %ld %ld",
                       (long)flatness,
                       (long)thickness);
}

_kernel_oserror* draw_stroke(const uint8_t* path,
                            const Draw::Matrix* matrix,
                            int32_t flatness,
                            int32_t thickness,
                            const uint32_t* cap_join,
                            const uint32_t* dash,
                            CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    UNUSED(cap_join);
    UNUSED(dash);
    return captureLogf(ws, "draw_stroke %ld %ld",
                       (long)flatness,
                       (long)thickness);
}

_kernel_oserror* draw_strokewithbdry(const uint8_t* path,
                                    const Draw::Matrix* matrix,
                                    int32_t flatness,
                                    int32_t thickness,
                                    const uint32_t* cap_join,
                                    const uint32_t* dash,
                                    CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    UNUSED(cap_join);
    UNUSED(dash);
    return captureLogf(ws, "draw_strokewithbdry %ld %ld",
                       (long)flatness,
                       (long)thickness);
}

_kernel_oserror* draw_thinstroke(const uint8_t* path,
                                const Draw::Matrix* matrix,
                                int32_t flatness,
                                const uint32_t* dash,
                                CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    UNUSED(dash);
    return captureLogf(ws, "draw_thinstroke %ld", (long)flatness);
}

_kernel_oserror* sprite_put(uint32_t reason,
                           const Sprite::Selector& sprite,
                           int32_t x,
                           int32_t y,
                           uint32_t gcol_action,
                           const int32_t* scale,
                           const ColourTrans::Block* table,
                           int32_t handle,
                           CoreWS& ws)
{
    // TODO(capture-replay): serialise referenced sprite content to disk
    // (including mask/palette/metadata) and log an asset reference here.
    UNUSED(sprite);
    UNUSED(scale);
    UNUSED(table);
    return captureLogf(ws, "sprite_put %u %ld %ld %u %ld",
                       (unsigned)reason,
                       (long)x,
                       (long)y,
                       (unsigned)gcol_action,
                       (long)handle);
}

_kernel_oserror* sprite_mask(uint32_t reason,
                            const Sprite::Selector& sprite,
                            int32_t x,
                            int32_t y,
                            uint32_t gcol_action,
                            const int32_t* scale,
                            const ColourTrans::Block* table,
                            int32_t handle,
                            CoreWS& ws)
{
    // TODO(capture-replay): serialise referenced sprite content to disk
    // (including mask/palette/metadata) and log an asset reference here.
    UNUSED(sprite);
    UNUSED(scale);
    UNUSED(table);
    return captureLogf(ws, "sprite_mask %u %ld %ld %u %ld",
                       (unsigned)reason,
                       (long)x,
                       (long)y,
                       (unsigned)gcol_action,
                       (long)handle);
}

_kernel_oserror* sprite_plotmasktransformed(uint32_t reason,
                                            const Sprite::Selector& sprite,
                                            uint32_t flags,
                                            const int32_t* source_rect,
                                            uint32_t gcol_action,
                                            const int32_t* matrix_or_coords,
                                            const ColourTrans::Block* table,
                                            CoreWS& ws)
{
    // TODO(capture-replay): preserve source-rect + transform data with asset
    // IDs so replay can reconstruct exact sprite SWI query behaviour.
    UNUSED(sprite);
    UNUSED(source_rect);
    UNUSED(matrix_or_coords);
    UNUSED(table);
    return captureLogf(ws, "sprite_plotmasktransformed %u %u %u",
                       (unsigned)reason,
                       (unsigned)flags,
                       (unsigned)gcol_action);
}

_kernel_oserror* sprite_plotspritetransformed(uint32_t reason,
                                              const Sprite::Selector& sprite,
                                              uint32_t flags,
                                              const int32_t* source_rect,
                                              uint32_t gcol_action,
                                              const int32_t* matrix_or_coords,
                                              const ColourTrans::Block* table,
                                              CoreWS& ws)
{
    // TODO(capture-replay): preserve source-rect + transform data with asset
    // IDs so replay can reconstruct exact sprite SWI query behaviour.
    UNUSED(sprite);
    UNUSED(source_rect);
    UNUSED(matrix_or_coords);
    UNUSED(table);
    return captureLogf(ws, "sprite_plotspritetransformed %u %u %u",
                       (unsigned)reason,
                       (unsigned)flags,
                       (unsigned)gcol_action);
}

_kernel_oserror* vdu5_char(uint8_t ch,
                          int32_t x,
                          int32_t y,
                          CoreWS& ws)
{
    return captureLogf(ws, "vdu5_char %u %ld %ld",
                       (unsigned)ch,
                       (long)x,
                       (long)y);
}

_kernel_oserror* vdu5_delete(int32_t x,
                            int32_t y,
                            CoreWS& ws)
{
    return captureLogf(ws, "vdu5_delete %ld %ld", (long)x, (long)y);
}

_kernel_oserror* vdu5_flush(CoreWS& ws)
{
    return captureLog(ws, "vdu5_flush");
}

void vdu5_changed(CoreWS& ws, uint32_t code)
{
    (void)captureLogf(ws, "vdu5_changed %u", (unsigned)code);
}

_kernel_oserror* font_declare(const char* name, uint32_t flags,
                             CoreWS& ws)
{
    UNUSED(name);
    return captureLogf(ws, "font_declare %u", (unsigned)flags);
}

_kernel_oserror* font_losefont(FontHandle handle, CoreWS& ws)
{
    return captureLogf(ws, "font_losefont %u", (unsigned)handle);
}

void font_fontslost(CoreWS& ws)
{
    (void)captureLog(ws, "font_fontslost");
}

_kernel_oserror* font_savecolours(CoreWS& ws)
{
    return captureLog(ws, "font_savecolours");
}

_kernel_oserror* font_restorecolours(CoreWS& ws)
{
    return captureLog(ws, "font_restorecolours");
}

_kernel_oserror* font_stringstart(uint32_t* max_chars_minus1,
                                 uint32_t* passes,
                                 CoreWS& ws)
{
    if (max_chars_minus1 != nullptr)
        *max_chars_minus1 = 0xFFFFu;
    if (passes != nullptr)
        *passes = 1;
    return captureLog(ws, "font_stringstart");
}

_kernel_oserror* font_stringend(CoreWS& ws)
{
    return captureLog(ws, "font_stringend");
}

_kernel_oserror* font_passstart(uint32_t pass,
                               CoreWS& ws)
{
    return captureLogf(ws, "font_passstart %u", (unsigned)pass);
}

_kernel_oserror* font_passend(uint32_t pass,
                             CoreWS& ws)
{
    return captureLogf(ws, "font_passend %u", (unsigned)pass);
}

_kernel_oserror* font_paintchunk(const uint8_t* chunk,
                                int32_t x,
                                int32_t y,
                                uint32_t length,
                                uint32_t pass,
                                CoreWS& ws)
{
    UNUSED(chunk);
    return captureLogf(ws, "font_paintchunk %u %ld %ld %u",
                       (unsigned)length,
                       (long)x,
                       (long)y,
                       (unsigned)pass);
}

_kernel_oserror* font_bg(uint32_t gcol, CoreWS& ws)
{
    return captureLogf(ws, "font_bg %u", (unsigned)gcol);
}

_kernel_oserror* font_fg(uint32_t gcol, CoreWS& ws)
{
    return captureLogf(ws, "font_fg %u", (unsigned)gcol);
}

_kernel_oserror* font_absbg(uint32_t bbGGRR00,
                            CoreWS& ws)
{
    return captureLogf(ws, "font_absbg %u", (unsigned)bbGGRR00);
}

_kernel_oserror* font_absfg(uint32_t bbGGRR00,
                            CoreWS& ws)
{
    return captureLogf(ws, "font_absfg %u", (unsigned)bbGGRR00);
}

_kernel_oserror* font_coloffset(int32_t offset,
                                CoreWS& ws)
{
    return captureLogf(ws, "font_coloffset %ld", (long)offset);
}

_kernel_oserror* jpeg_ctrans_handle(void* outTableDescriptor,
                                    CoreWS& ws)
{
    UNUSED(outTableDescriptor);
    return captureLogf(ws, "jpeg_ctrans_handle");
}

_kernel_oserror* jpeg_plotscaled(const uint8_t* jpeg,
                                int32_t x,
                                int32_t y,
                                const int32_t* scale,
                                uint32_t length,
                                uint32_t flags,
                                CoreWS& ws)
{
    // TODO(capture-replay): write JPEG bytes to disk and log a content ID.
    // Replay should load by ID rather than passing synthetic buffers.
    UNUSED(jpeg);
    UNUSED(scale);
    return captureLogf(ws, "jpeg_plotscaled %ld %ld %u %u",
                       (long)x,
                       (long)y,
                       (unsigned)length,
                       (unsigned)flags);
}

_kernel_oserror* jpeg_plottransformed(const uint8_t* jpeg,
                                     uint32_t flags,
                                     const int32_t* matrix_or_coords,
                                     uint32_t length,
                                     CoreWS& ws)
{
    // TODO(capture-replay): write JPEG bytes to disk and log a content ID.
    // Replay should load by ID rather than passing synthetic buffers.
    UNUSED(jpeg);
    UNUSED(matrix_or_coords);
    return captureLogf(ws, "jpeg_plottransformed %u %u",
                       (unsigned)flags,
                       (unsigned)length);
}

_kernel_oserror* screendump_dump(int32_t handle)
{
    return captureLogGlobalf("screendump_dump %ld", (long)handle);
}

_kernel_oserror* picture_insert(const uint8_t* path,
                               int32_t bl_x, int32_t bl_y,
                               int32_t br_x, int32_t br_y,
                               int32_t tl_x, int32_t tl_y,
                               CoreWS& ws)
{
    UNUSED(path);
    return captureLogf(ws, "picture_insert %ld %ld %ld %ld %ld %ld",
                       (long)bl_x, (long)bl_y,
                       (long)br_x, (long)br_y,
                       (long)tl_x, (long)tl_y);
}

_kernel_oserror* miscop_decode(uint32_t reason,
                              _kernel_swi_regs* args,
                              CoreWS& ws)
{
    if (args == nullptr)
        return captureLogf(ws, "miscop_decode %u", (unsigned)reason);

    return captureLogf(ws, "miscop_decode %u %d %d %d %d %d %d %d",
                       (unsigned)reason,
                       (int)args->r[1], (int)args->r[2], (int)args->r[3],
                       (int)args->r[4], (int)args->r[5], (int)args->r[6],
                       (int)args->r[7]);
}
