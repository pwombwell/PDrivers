#include "Core/PDriver.h"

#include "JobWS.h"
#include "PDriverCapture.h"

#include "Core/Device.h"
#include "Core/Job.h"
#include "Core/UserRectangle.h"
#include "Core/Workspace.h"

#include "RLib/OSGBPB.h"

#include <string.h>

static CoreWS* g_captureWs = nullptr;
static const char kCapturePrinterName[] = "PDriverCapture";

static _kernel_oserror* captureWrite(const CoreWS& ws, const char* text)
{
    if (text == nullptr || ws.currenthandle == 0u)
        return nullptr;

    int unwritten = 0;
    return OSGBPB::xwrite(ws.currenthandle, text, (int)strlen(text), unwritten);
}

static _kernel_oserror* captureLog(const CoreWS& ws, const char* name)
{
    _kernel_oserror* err = captureWrite(ws, name);
    if (err != nullptr)
        return err;

    return captureWrite(ws, "\n");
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
    UNUSED(regs);
    return captureLogGlobal("configure_vetinfo");
}

_kernel_oserror* configure_makeerror(uint32_t mask,
                                    uint32_t value,
                                    uint32_t features,
                                    CoreWS& ws)
{
    UNUSED(mask);
    UNUSED(value);
    UNUSED(features);
    return captureLog(ws, "configure_makeerror");
}

_kernel_oserror* configure_setprinter(CoreWS& ws)
{
    return captureLog(ws, "configure_setprinter");
}

_kernel_oserror* configure_setdriver(const CoreSetDriverArgs* args,
                                    CoreWS& ws)
{
    UNUSED(args);
    return captureLog(ws, "configure_setdriver");
}

_kernel_oserror* managejob_allocate(const CoreWS& ws,
                                   CoreJobWS** job_ws_out)
{
    _kernel_oserror* err = captureLog(ws, "managejob_allocate");
    if (err != nullptr)
        return err;

    if (job_ws_out == nullptr)
        return nullptr;

    void* block = nullptr;
    err = rma_claim(sizeof(JobWS), block);
    if (err != nullptr)
        return err;

    memset(block, 0, sizeof(JobWS));
    *job_ws_out = (CoreJobWS*)block;
    return nullptr;
}

_kernel_oserror* managejob_init(const char* title,
                               CoreJobWS* job_ws,
                               CoreWS& ws)
{
    UNUSED(title);
    UNUSED(job_ws);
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
    UNUSED(copies);
    UNUSED(page_sequence);
    UNUSED(page_number);

    JobWS* jobWs = (JobWS*)ws.currentws;
    if (jobWs != nullptr)
        jobWs->m_currentRect = ws.currentws->rectlist.head();

    return captureLog(ws, "pagebox_setup");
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
    UNUSED(copies_in);
    _kernel_oserror* err = captureLog(ws, "pagebox_nextbox");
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
    UNUSED(left);
    UNUSED(bottom);
    UNUSED(right);
    UNUSED(top);
    return captureLog(ws, "pagebox_setnewbox");
}

_kernel_oserror* colour_setrealrgb(uint32_t bbGGRR00, CoreWS& ws)
{
    UNUSED(bbGGRR00);
    return captureLog(ws, "colour_setrealrgb");
}

uint8_t colour_rgbtopixval(uint32_t bbGGRR00, CoreWS& ws)
{
    UNUSED(ws);
    return (uint8_t)((bbGGRR00 >> 8) & 0xFFu);
}

void colour_rgbtopixvalwide(uint32_t bbGGRR00,
                            uint32_t* value_out,
                            uint32_t* bytes_out,
                            CoreWS& ws)
{
    UNUSED(ws);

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
    UNUSED(x2); \
    UNUSED(y2); \
    UNUSED(x1); \
    UNUSED(y1); \
    UNUSED(x0); \
    UNUSED(y0); \
    return captureLog(ws, #NAME); \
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
                                  const int32_t* matrix,
                                  int32_t flatness,
                                  CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    UNUSED(flatness);
    return captureLog(ws, "draw_boundaryonly");
}

_kernel_oserror* draw_interiornobdry(const uint8_t* path,
                                    uint32_t flags,
                                    const int32_t* matrix,
                                    int32_t flatness,
                                    CoreWS& ws)
{
    UNUSED(path);
    UNUSED(flags);
    UNUSED(matrix);
    UNUSED(flatness);
    return captureLog(ws, "draw_interiornobdry");
}

_kernel_oserror* draw_interior(const uint8_t* path,
                              uint32_t flags,
                              const int32_t* matrix,
                              int32_t flatness,
                              CoreWS& ws)
{
    UNUSED(path);
    UNUSED(flags);
    UNUSED(matrix);
    UNUSED(flatness);
    return captureLog(ws, "draw_interior");
}

_kernel_oserror* draw_interiorwithbdry(const uint8_t* path,
                                      uint32_t flags,
                                      const int32_t* matrix,
                                      int32_t flatness,
                                      CoreWS& ws)
{
    UNUSED(path);
    UNUSED(flags);
    UNUSED(matrix);
    UNUSED(flatness);
    return captureLog(ws, "draw_interiorwithbdry");
}

_kernel_oserror* draw_strokenobdry(const uint8_t* path,
                                  const int32_t* matrix,
                                  int32_t flatness,
                                  int32_t thickness,
                                  const uint32_t* cap_join,
                                  const uint32_t* dash,
                                  CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    UNUSED(flatness);
    UNUSED(thickness);
    UNUSED(cap_join);
    UNUSED(dash);
    return captureLog(ws, "draw_strokenobdry");
}

_kernel_oserror* draw_stroke(const uint8_t* path,
                            const int32_t* matrix,
                            int32_t flatness,
                            int32_t thickness,
                            const uint32_t* cap_join,
                            const uint32_t* dash,
                            CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    UNUSED(flatness);
    UNUSED(thickness);
    UNUSED(cap_join);
    UNUSED(dash);
    return captureLog(ws, "draw_stroke");
}

_kernel_oserror* draw_strokewithbdry(const uint8_t* path,
                                    const int32_t* matrix,
                                    int32_t flatness,
                                    int32_t thickness,
                                    const uint32_t* cap_join,
                                    const uint32_t* dash,
                                    CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    UNUSED(flatness);
    UNUSED(thickness);
    UNUSED(cap_join);
    UNUSED(dash);
    return captureLog(ws, "draw_strokewithbdry");
}

_kernel_oserror* draw_thinstroke(const uint8_t* path,
                                const int32_t* matrix,
                                int32_t flatness,
                                const uint32_t* dash,
                                CoreWS& ws)
{
    UNUSED(path);
    UNUSED(matrix);
    UNUSED(flatness);
    UNUSED(dash);
    return captureLog(ws, "draw_thinstroke");
}

_kernel_oserror* sprite_put(uint32_t reason,
                           const Sprite::Selector& sprite,
                           int32_t x,
                           int32_t y,
                           uint32_t gcol_action,
                           const int32_t* scale,
                           const ColourTransBlock* table,
                           int32_t handle,
                           CoreWS& ws)
{
    UNUSED(reason);
    UNUSED(sprite);
    UNUSED(x);
    UNUSED(y);
    UNUSED(gcol_action);
    UNUSED(scale);
    UNUSED(table);
    UNUSED(handle);
    return captureLog(ws, "sprite_put");
}

_kernel_oserror* sprite_mask(uint32_t reason,
                            const Sprite::Selector& sprite,
                            int32_t x,
                            int32_t y,
                            uint32_t gcol_action,
                            const int32_t* scale,
                            const ColourTransBlock* table,
                            int32_t handle,
                            CoreWS& ws)
{
    UNUSED(reason);
    UNUSED(sprite);
    UNUSED(x);
    UNUSED(y);
    UNUSED(gcol_action);
    UNUSED(scale);
    UNUSED(table);
    UNUSED(handle);
    return captureLog(ws, "sprite_mask");
}

_kernel_oserror* sprite_plotmasktransformed(uint32_t reason,
                                            const Sprite::Selector& sprite,
                                            uint32_t flags,
                                            const int32_t* source_rect,
                                            uint32_t gcol_action,
                                            const int32_t* matrix_or_coords,
                                            const ColourTransBlock* table,
                                            CoreWS& ws)
{
    UNUSED(reason);
    UNUSED(sprite);
    UNUSED(flags);
    UNUSED(source_rect);
    UNUSED(gcol_action);
    UNUSED(matrix_or_coords);
    UNUSED(table);
    return captureLog(ws, "sprite_plotmasktransformed");
}

_kernel_oserror* sprite_plotspritetransformed(uint32_t reason,
                                              const Sprite::Selector& sprite,
                                              uint32_t flags,
                                              const int32_t* source_rect,
                                              uint32_t gcol_action,
                                              const int32_t* matrix_or_coords,
                                              const ColourTransBlock* table,
                                              CoreWS& ws)
{
    UNUSED(reason);
    UNUSED(sprite);
    UNUSED(flags);
    UNUSED(source_rect);
    UNUSED(gcol_action);
    UNUSED(matrix_or_coords);
    UNUSED(table);
    return captureLog(ws, "sprite_plotspritetransformed");
}

_kernel_oserror* vdu5_char(uint8_t ch,
                          int32_t x,
                          int32_t y,
                          CoreWS& ws)
{
    UNUSED(ch);
    UNUSED(x);
    UNUSED(y);
    return captureLog(ws, "vdu5_char");
}

_kernel_oserror* vdu5_delete(int32_t x,
                            int32_t y,
                            CoreWS& ws)
{
    UNUSED(x);
    UNUSED(y);
    return captureLog(ws, "vdu5_delete");
}

_kernel_oserror* vdu5_flush(CoreWS& ws)
{
    return captureLog(ws, "vdu5_flush");
}

void vdu5_changed(CoreWS& ws, uint32_t code)
{
    UNUSED(code);
    (void)captureLog(ws, "vdu5_changed");
}

_kernel_oserror* font_declare(const char* name, uint32_t flags,
                             CoreWS& ws)
{
    UNUSED(name);
    UNUSED(flags);
    return captureLog(ws, "font_declare");
}

_kernel_oserror* font_losefont(FontHandle handle, CoreWS& ws)
{
    UNUSED(handle);
    return captureLog(ws, "font_losefont");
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
    UNUSED(pass);
    return captureLog(ws, "font_passstart");
}

_kernel_oserror* font_passend(uint32_t pass,
                             CoreWS& ws)
{
    UNUSED(pass);
    return captureLog(ws, "font_passend");
}

_kernel_oserror* font_paintchunk(const uint8_t* chunk,
                                int32_t x,
                                int32_t y,
                                uint32_t length,
                                uint32_t pass,
                                CoreWS& ws)
{
    UNUSED(chunk);
    UNUSED(x);
    UNUSED(y);
    UNUSED(length);
    UNUSED(pass);
    return captureLog(ws, "font_paintchunk");
}

_kernel_oserror* font_bg(uint32_t gcol, CoreWS& ws)
{
    UNUSED(gcol);
    return captureLog(ws, "font_bg");
}

_kernel_oserror* font_fg(uint32_t gcol, CoreWS& ws)
{
    UNUSED(gcol);
    return captureLog(ws, "font_fg");
}

_kernel_oserror* font_absbg(uint32_t bbGGRR00,
                            CoreWS& ws)
{
    UNUSED(bbGGRR00);
    return captureLog(ws, "font_absbg");
}

_kernel_oserror* font_absfg(uint32_t bbGGRR00,
                            CoreWS& ws)
{
    UNUSED(bbGGRR00);
    return captureLog(ws, "font_absfg");
}

_kernel_oserror* font_coloffset(int32_t offset,
                                CoreWS& ws)
{
    UNUSED(offset);
    return captureLog(ws, "font_coloffset");
}

_kernel_oserror* jpeg_ctrans_handle(void)
{
    return captureLogGlobal("jpeg_ctrans_handle");
}

_kernel_oserror* jpeg_plotscaled(const uint8_t* jpeg,
                                int32_t x,
                                int32_t y,
                                const int32_t* scale,
                                uint32_t length,
                                uint32_t flags,
                                CoreWS& ws)
{
    UNUSED(jpeg);
    UNUSED(x);
    UNUSED(y);
    UNUSED(scale);
    UNUSED(length);
    UNUSED(flags);
    return captureLog(ws, "jpeg_plotscaled");
}

_kernel_oserror* jpeg_plottransformed(const uint8_t* jpeg,
                                     uint32_t flags,
                                     const int32_t* matrix_or_coords,
                                     uint32_t length,
                                     CoreWS& ws)
{
    UNUSED(jpeg);
    UNUSED(flags);
    UNUSED(matrix_or_coords);
    UNUSED(length);
    return captureLog(ws, "jpeg_plottransformed");
}

_kernel_oserror* screendump_dump(int32_t handle)
{
    UNUSED(handle);
    return captureLogGlobal("screendump_dump");
}

_kernel_oserror* picture_insert(const uint8_t* path,
                               int32_t bl_x, int32_t bl_y,
                               int32_t br_x, int32_t br_y,
                               int32_t tl_x, int32_t tl_y,
                               CoreWS& ws)
{
    UNUSED(path);
    UNUSED(bl_x);
    UNUSED(bl_y);
    UNUSED(br_x);
    UNUSED(br_y);
    UNUSED(tl_x);
    UNUSED(tl_y);
    return captureLog(ws, "picture_insert");
}

_kernel_oserror* miscop_decode(uint32_t reason,
                              CoreWS& ws,
                              int* args)
{
    UNUSED(reason);
    UNUSED(args);
    return captureLog(ws, "miscop_decode");
}

