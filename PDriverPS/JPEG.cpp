#include "Core/PDriver.h"

#include "GlobalWS.h"
#include "JobWS.h"
#include "PDriverPS.h"
#include "Private.h"

#include "Core/Constants.h"
#include "Core/Device.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include "RLibX/Sprite.h"

#include <stddef.h>

enum PS_JPEG_Flags {
    PS_JPEG_Flags_None            = 0,
    PS_JPEG_Flags_Image_Grey      = 1u << 0, // from source image.
    PS_JPEG_Flags_Printer_Grey    = 1u << 1  // from pdriver.
};
DEFINE_ENUM_BITWISE_OPERATORS(PS_JPEG_Flags);

static inline Sprite::Area **jpeg_buffer_sprite_slot(PDriverWS& psWS)
{
    return (Sprite::Area **)&psWS.globaltempws.jpegPlotting.jpeg_buffer_sprite;
}

static MyError jpeg_translate_by(int32_t x,
                                         int32_t y,
                                         PDriverWS& psWS)
{
    if ((x | y) == 0) {
        return nullptr;
    }
    MyError err = output_coordpair(x, y, psWS);
    if (err) {
        return err;
    }
    return output_immstring("T\n", psWS);
}

static MyError jpeg_scaling(const Sprite::ScaleFactor *scale,
                                    int32_t height,
                                    const CoreJobWS *core_job_ws,
                                    PDriverWS& psWS)
{
    int32_t scale_x = 1;
    int32_t scale_y = 1;
    int32_t scale_x_den = 1;
    int32_t scale_y_den = 1;

    if (scale) {
        scale_x = (int32_t)scale->multiplierX;
        scale_y = (int32_t)scale->multiplierY;
        scale_x_den = (int32_t)scale->divisorX;
        scale_y_den = (int32_t)scale->divisorY;
    }

    scale_x <<= core_job_ws->screenVars.currxeig;
    scale_y <<= core_job_ws->screenVars.curryeig;

    MyError err;
    if ((err = output_coordpair(scale_x, scale_x_den, psWS)) != nullptr)
        return err;
    if ((err = output_coordpair(scale_y, scale_y_den, psWS)) != nullptr)
        return err;
    if ((err = output_immstring("SS\n", psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(height, psWS)) != nullptr)
        return err;

    return output_immstring("JM\n", psWS);
}

static MyError jpeg_output_to_buffersprite(const JPEG::Info& info, PDriverWS& psWS)
{
    MyError err;

    uint32_t bytes = (info.width() << 3) + 64;
    void* block;
    if ((err = rma_claim(bytes, block)) != nullptr)
        return err;

    Sprite::Area* spriteArea = (Sprite::Area*)block;
    psWS.globaltempws.jpegPlotting.jpeg_buffer_sprite = spriteArea;

    spriteArea->view().initialiseCheekily(bytes);

    Sprite::Selector selector(spriteArea, "jp");
    static const Sprite::ModeWord jpeg_deep_sp32 = 0x301680B5;

    if ((err = Sprite::create(selector, false, info.width(), 2, jpeg_deep_sp32)) != nullptr)
        return err;

    Sprite::VDUContext& save(psWS.globaltempws.jpegPlotting.jpeg_buffersp_save);
    if ((err = Sprite::switchOutputToSprite(selector, nullptr, save)) != nullptr)
        return err;

    return nullptr;
}

static void jpeg_release_buffersprite(PDriverWS& psWS)
{
    Sprite::Area* sprite_area = *jpeg_buffer_sprite_slot(psWS);
    if (sprite_area == nullptr)
        return;

    const Sprite::VDUContext& save(psWS.globaltempws.jpegPlotting.jpeg_buffersp_save);
    (void)save.restore();

    (void)rma_free(sprite_area);
}

static MyError jpeg_psimage_output_from_sprite(const uint8_t *jpeg, uint32_t length,
                                               const JPEG::Info& info, PS_JPEG_Flags psFlags,
                                               PDriverWS& psWS)
{
    MyError err;
    
    if ((err = XJPEG_PDriverIntercept(0)) != nullptr)
        return err;

    Sprite::AreaView spriteArea = psWS.globaltempws.jpegPlotting.jpeg_buffer_sprite;
    Sprite::HeaderView firstSprite = spriteArea.firstSprite();

    uint8_t* image_base = firstSprite.imagePtr();
    image_base += info.width() * 4; // -> 2nd row (ie bottom row) of sprite image
    uint32_t *row = (uint32_t *)image_base;

    int32_t y = 0; // JPEG y plot coord starts at 0
    uint32_t rows_left = info.height();

    while (rows_left > 0) {
        if ((err = XJPEG_PlotScaled(jpeg, 0, y, nullptr, length, 0)) != nullptr)
            return err;

        uint32_t index = 0;
        while (index < (info.width() << 2)) {
            uint32_t pixel = row[index >> 2];

            if (psFlags == PS_JPEG_Flags_None) {
                if ((err = output_hexbyte((uint8_t)(pixel & 0xFF), psWS)) != nullptr)
                    return err;
                if ((err = output_hexbyte((uint8_t)((pixel >> 8) & 0xFF), psWS)) != nullptr)
                    return err;
                if ((err = output_hexbyte((uint8_t)((pixel >> 16) & 0xFF), psWS)) != nullptr)
                    return err;
            } else if (!!(psFlags & PS_JPEG_Flags_Printer_Grey)) {
                uint32_t red = pixel & 0xFF;
                uint32_t green = (pixel >> 8) & 0xFF;
                uint32_t blue = (pixel >> 16) & 0xFF;
                uint32_t grey = red * 5 + green * 9 + blue * 2;
                grey >>= 4;
                if ((err = output_hexbyte((uint8_t)grey, psWS)) != nullptr)
                    return err;
            } else {
                if ((err = output_hexbyte((uint8_t)((pixel >> 8) & 0xFF), psWS)) != nullptr)
                    return err;
            }

            index += 4;
            if ((index & (31u * 4u)) != 0 && index != (info.width() << 2)) {
                continue;
            }
            err = output_immstring("\n", psWS);
            if (err) {
                return err;
            }
            if (index != (info.width() << 2)) {
                continue;
            }
        }

        y -= 2;
        rows_left -= 1;
    }

    return nullptr;
}

static MyError jpeg_do_outputL2(const uint8_t *jpeg, uint32_t length,
                                const JPEG::Info& info, PS_JPEG_Flags psFlags,
                                JobWS& jobWS, PDriverWS& psWS)
{
    MyError err;
    
    if ((err = output_coordpair(info.width(), info.height(), psWS)) != nullptr)
        return err;

    if (!!(psFlags & PS_JPEG_Flags_Image_Grey)) {
        if ((err = output_immstring("J8\n", psWS)) != nullptr)
            return err;

        Ascii85 ascii85(jobWS);

        if ((err = ascii85.begin()) != nullptr)
            return err;

        if ((err = ascii85.output(jpeg, length)) != nullptr)
            return err;

        return ascii85.end();
    }

    if (psFlags == PS_JPEG_Flags_None) {
        if ((err = output_immstring("J32\n", psWS)) != nullptr)
            return err;

        Ascii85 ascii85(jobWS);

        if ((err = ascii85.begin()) != nullptr)
            return err;
        if ((err = ascii85.output(jpeg, length)) != nullptr)
            return err;

        return ascii85.end();
    }

    if ((err = output_immstring("J8G\n", psWS)) != nullptr)
        return err;
    if ((err = jpeg_output_to_buffersprite(info, psWS)) != nullptr)
        return err;

    return jpeg_psimage_output_from_sprite(jpeg, length, info, psFlags, psWS);
}

static MyError jpeg_do_output(const uint8_t *jpeg, uint32_t length,
                              const JPEG::Info& info, PS_JPEG_Flags psFlags,
                              JobWS& jobWS, PDriverWS& psWS)
{
    MyError err;

    if (jobWS.document().level2()) {
        if ((err = jpeg_do_outputL2(jpeg, length, info, psFlags, jobWS, psWS)) != nullptr)
            return err;
    } else {
        if ((err = jpeg_output_to_buffersprite(info, psWS)) != nullptr)
            return err;
        if ((err = output_coordpair(info.width(), info.height(), psWS)) != nullptr)
            return err;
        if (psFlags != PS_JPEG_Flags_None) {
            err = output_immstring("J8\n", psWS);
        } else {
            err = output_immstring("J32\n", psWS);
        }
        if (err) {
            return err;
        }
        if ((err = jpeg_psimage_output_from_sprite(jpeg, length, info, psFlags, psWS)) != nullptr)
            return err;
    }

    if ((err = output_grestore(jobWS, psWS)) != nullptr)
        return err;

    return XJPEG_PDriverIntercept(1);
}

static MyError jpeg_trans_matrix_scaling(const JPEG::Info& info, PDriverWS& psWS)
{
    MyError err;

    if ((err = output_coordpair(180, info.dpiX(), psWS)) != nullptr)
        return err;
    if ((err = output_coordpair(180, info.dpiY(), psWS)) != nullptr)
        return err;
    if ((err = output_immstring("SS\n", psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(info.height(), psWS)) != nullptr)
        return err;

    return output_immstring("JM\n", psWS);
}

MyError jpeg_ctrans_handle(void* outTableDescriptor,
                                   CoreWS& ws) {
    (void)outTableDescriptor;
    (void)ws;
    return nullptr;
}

MyError jpeg_plotscaled(const uint8_t *jpeg,
                        uint32_t length,
                        uint32_t flags,
                        OS::Unit x,
                        OS::Unit y,
                        const Sprite::ScaleFactor *scale,
                        CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS& job = (JobWS&)*ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    PS_JPEG_Flags psFlags = PS_JPEG_Flags_None;
    MyError err = nullptr;

    if (ws.counting_pass)
        return nullptr;

    *jpeg_buffer_sprite_slot(psWS) = 0;

#if PSCoordSpeedUps
    if ((err = ensure_OScoords(job, psWS)) != nullptr)
        return err;
#endif

    if ((err = output_gsave(job, psWS)) != nullptr)
        return err;
    if ((err = jpeg_translate_by(x.raw(), y.raw(), psWS)) != nullptr)
        return err;

    JPEG::Info info;
    if ((err = info.parse(jpeg, length)) != nullptr)
        return err;

    if ((err = jpeg_scaling(scale, info.height(), &job, psWS)) != nullptr)
        return err;

    if (info.monochrome())
        psFlags |= PS_JPEG_Flags_Image_Grey;
    if (!!(core_job_ws->info.features & PDriverInfo::Colour_Colour))
        psFlags |= PS_JPEG_Flags_Printer_Grey;

    err = jpeg_do_output(jpeg, length, info, psFlags, job, psWS);

    // Clean up after jpeg_do_output()
    jpeg_release_buffersprite(psWS);
    
    return err;
}

static MyError commonPrologue(const uint8_t* jpeg, uint32_t length,
                              JPEG::Info& info, PS_JPEG_Flags& psFlags, PDriverWS& ws)
{
    MyError err;
    JobWS& job = (JobWS&)*ws.currentws;

    psFlags = PS_JPEG_Flags_None;
    *jpeg_buffer_sprite_slot(ws) = 0;

    if ((err = info.parse(jpeg, length)) != nullptr)
        return err;

    if (info.monochrome())
        psFlags |= PS_JPEG_Flags_Image_Grey;
    if (!!(job.info.features & PDriverInfo::Colour_Colour))
        psFlags |= PS_JPEG_Flags_Printer_Grey;

    job.document().clearSourceClip();

#if PSCoordSpeedUps
    if ((err = ensure_OScoords(job, ws)) != nullptr)
        return err;
#endif

    if ((err = output_gsave(job, ws)) != nullptr)
        return err;

    return nullptr;
}

MyError jpeg_plottransformed(const uint8_t *jpeg, uint32_t length,
                             const Draw::Matrix& matrix, CoreWS& ws)
{
    MyError err;
    PDriverWS& psWS = (PDriverWS&)ws;
    JobWS& job = (JobWS&)*ws.currentws;

    if (ws.counting_pass)
        return nullptr;

    JPEG::Info info;
    PS_JPEG_Flags psFlags;
    if ((err = commonPrologue(jpeg, length, info, psFlags, psWS)) != nullptr)
        return err;

    if ((err = output_numberspace(matrix.a.raw(), psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(matrix.b.raw(), psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(matrix.c.raw(), psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(matrix.d.raw(), psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(matrix.e.raw(), psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(matrix.f.raw(), psWS)) != nullptr)
        return err;

    if ((err = output_immstring("SDM\n", psWS)) != nullptr)
        return err;
    if ((err = jpeg_trans_matrix_scaling(info, psWS)) != nullptr)
        return err;

    err = jpeg_do_output(jpeg, length, info, psFlags, job, psWS);

    // Clean up after jpeg_do_output()
    jpeg_release_buffersprite(psWS);

    return err;
}

MyError jpeg_plottransformed(const uint8_t *jpeg, uint32_t length,
                             const Sprite::Coords& coords, CoreWS& ws)
{
    MyError err;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    JobWS& job = (JobWS&)*ws.currentws;

    if (ws.counting_pass)
        return nullptr;

    JPEG::Info info;
    PS_JPEG_Flags psFlags;
    if ((err = commonPrologue(jpeg, length, info, psFlags, psWS)) != nullptr)
        return err;

    for (int i = 0; i < 4; ++i) {
        if ((err = output_numberspace(coords[i].x.raw(), psWS)) != nullptr)
            return err;
        if ((err = output_numberspace(coords[i].y.raw(), psWS)) != nullptr)
            return err;
    }

    // Output the width and height in pixels - negate height (coordinate flip).
    if ((err = output_coordpair(info.width(), -info.height(), psWS)) != nullptr)
        return err;

    // fit into parallogram command (PAR in prologue).
    if ((err = output_immstring("PAR\n", psWS)) != nullptr)
        return err;

    if ((err = output_immstring("1 1 1 1 SS\n", psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(info.height(), psWS)) != nullptr)
        return err;
    if ((err = output_immstring("JM\n", psWS)) != nullptr)
        return err;

    err = jpeg_do_output(jpeg, length, info, psFlags, job, psWS);

    // Clean up after jpeg_do_output()
    jpeg_release_buffersprite(psWS);

    return err;
}
