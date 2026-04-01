#include "Core/PDriver.h"
#include "JPEG.h"

#include "JobWS.h"
#include "PDriverPDF.h"
#include "Private.h"

#include "Core/Constants.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <stddef.h>

static MyError jpeg_output_realspace(PDriverWS& psWS,
                                             int32_t numerator,
                                             int32_t denominator) {
    MyError err = output_real(numerator, denominator, psWS);
    if (err)
        return err;

    return output_character(' ', psWS);
}

template<uint8_t T>
MyError jpeg_output_fixed_space(const Base::Fixed<T>& v, PDriverWS& psWS)
{
    return jpeg_output_realspace(psWS, v.raw(), 1u<<T);
}

static MyError jpeg_output_fixed16_16_space(PDriverWS& psWS,
                                                    int32_t value) {
    return jpeg_output_realspace(psWS, value, 65536);
}

static MyError jpeg_output_fixed24_8_space(PDriverWS& psWS,
                                                   int32_t value) {
    return jpeg_output_realspace(psWS, value, 256);
}

MyError jpeg_ctrans_handle(void* outTableDescriptor,
                                   CoreWS& ws) {
    (void)outTableDescriptor;
    (void)ws;
    return nullptr;
}

MyError jpeg_plotscaled(const uint8_t *jpeg,
                                int32_t x,
                                int32_t y,
                                const int32_t *scale,
                                uint32_t length,
                                uint32_t flags,
                                CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    (void)flags;
    MyError err = nullptr;

    if (ws.counting_pass != 0u) {
        return nullptr;
    }

    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t info_flags = 0;
    uint32_t xdpi = 0;
    uint32_t ydpi = 0;
    err = XJPEG_Info(1, jpeg, length, &width, &height, &info_flags, &xdpi, &ydpi);
    if (err) {
        return err;
    }
    (void)xdpi;
    (void)ydpi;

    PDF::ImageColourSpace colourSpace = ((info_flags & 1u) != 0) ?
                                        PDF::ImageColourSpace_Gray :
                                        PDF::ImageColourSpace_Rgb;
    PDF::ImageRecord* imageRecord = nullptr;
    err = ps_job_ws->m_pdfDocument.registerImage(jpeg, length, width, height,
                                                 colourSpace, psWS, imageRecord);
    if (err) {
        return err;
    }

    int32_t xmag = 1;
    int32_t ymag = 1;
    int32_t xdiv = 1;
    int32_t ydiv = 1;
    if (scale) {
        xmag = scale[0];
        ymag = scale[1];
        xdiv = scale[2];
        ydiv = scale[3];
    }

    int64_t scale_x = (int64_t)width * xmag * (1 << core_job_ws->screenVars.currxeig);
    int64_t scale_y = (int64_t)height * ymag * (1 << core_job_ws->screenVars.curryeig);
    scale_x = xdiv ? (scale_x / xdiv) : scale_x;
    scale_y = ydiv ? (scale_y / ydiv) : scale_y;

    int32_t draw_w = (int32_t)scale_x;
    int32_t draw_h = (int32_t)scale_y;
    int32_t draw_x = x;
    int32_t draw_y = y;

    if ((err = output_immstring("q\n", psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(draw_w, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(0, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(0, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(draw_h, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(draw_x, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(draw_y, psWS)) != nullptr)
        return err;
    if ((err = output_immstring("cm\n", psWS)) != nullptr)
        return err;

    if ((err = output_immstring("/Im", psWS)) != nullptr)
        return err;
    if ((err = output_number((int32_t)imageRecord->objectId().value(), psWS)) != nullptr)
        return err;
    if ((err = output_immstring(" Do\nQ\n", psWS)) != nullptr)
        return err;

    return nullptr;
}

MyError jpeg_plottransformed(const uint8_t* jpeg, uint32_t length,
                             Draw::Matrix* matrixPtr, Sprite::Coords* coordsPtr,
                             CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    MyError err = nullptr;

    if (ws.counting_pass)
        return nullptr;

    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t info_flags = 0;
    uint32_t xdpi = 0;
    uint32_t ydpi = 0;
    err = XJPEG_Info(1, jpeg, length, &width, &height, &info_flags, &xdpi, &ydpi);
    if (err) {
        return err;
    }

    PDF::ImageColourSpace colourSpace = ((info_flags & 1u) != 0) ?
                                        PDF::ImageColourSpace_Gray :
                                        PDF::ImageColourSpace_Rgb;
    PDF::ImageRecord* imageRecord = nullptr;
    err = ps_job_ws->m_pdfDocument.registerImage(jpeg, length, width, height,
                                                 colourSpace, psWS, imageRecord);
    if (err) {
        return err;
    }

    err = output_immstring("q\n", psWS);
    if (err) {
        return err;
    }

    if (coordsPtr != nullptr) {
        const Sprite::Coords& coords(*coordsPtr);

        Draw::Unit a = coords[1].x - coords[0].x; // x1 - x0;
        Draw::Unit b = coords[1].y - coords[0].y; // y1 - y0;
        Draw::Unit c = coords[3].x - coords[0].x; // x3 - x0;
        Draw::Unit d = coords[3].y - coords[0].y; // y3 - y0;
        Draw::Unit e = coords[0].x;               // x0;
        Draw::Unit f = coords[0].y;               // y0;

        if ((err = jpeg_output_fixed_space(a, psWS)) != nullptr)
            return err;
        if ((err = jpeg_output_fixed_space(b, psWS)) != nullptr)
            return err;
        if ((err = jpeg_output_fixed_space(c, psWS)) != nullptr)
            return err;
        if ((err = jpeg_output_fixed_space(d, psWS)) != nullptr)
            return err;
        if ((err = jpeg_output_fixed_space(e, psWS)) != nullptr)
            return err;
        if ((err = jpeg_output_fixed_space(f, psWS)) != nullptr)
            return err;
    } else {
        const Draw::Matrix& matrix(*matrixPtr);

        if ((err = jpeg_output_fixed_space(matrix.a, psWS)) != nullptr)
            return err;
        if ((err = jpeg_output_fixed_space(matrix.b, psWS)) != nullptr)
            return err;
        if ((err = jpeg_output_fixed_space(matrix.c, psWS)) != nullptr)
            return err;
        if ((err = jpeg_output_fixed_space(matrix.d, psWS)) != nullptr)
            return err;
        if ((err = jpeg_output_fixed_space(matrix.e, psWS)) != nullptr)
            return err;
        if ((err = jpeg_output_fixed_space(matrix.f, psWS)) != nullptr)
            return err;
        if ((err = output_immstring("cm\n", psWS)) != nullptr)
            return err;

        uint32_t xdpi_scale = xdpi;
        uint32_t ydpi_scale = ydpi;
        if (xdpi_scale == 0u) {
            xdpi_scale = 180u;
        }
        if (ydpi_scale == 0u) {
            ydpi_scale = 180u;
        }

        if ((err = jpeg_output_realspace(psWS, 180, (int32_t)xdpi_scale)) != nullptr)
            return err;
        if ((err = output_numberspace(0, psWS)) != nullptr)
            return err;
        if ((err = output_numberspace(0, psWS)) != nullptr)
            return err;
        if ((err = jpeg_output_realspace(psWS, 180, (int32_t)ydpi_scale)) != nullptr)
            return err;
        if ((err = output_numberspace(0, psWS)) != nullptr)
            return err;
        if ((err = output_numberspace(0, psWS)) != nullptr)
            return err;
        if ((err = output_immstring("cm\n", psWS)) != nullptr)
            return err;

        if ((err = output_numberspace((int32_t)width, psWS)) != nullptr)
            return err;
        if ((err = output_numberspace(0, psWS)) != nullptr)
            return err;
        if ((err = output_numberspace(0, psWS)) != nullptr)
            return err;
        if ((err = output_numberspace((int32_t)height, psWS)) != nullptr)
            return err;
        if ((err = output_numberspace(0, psWS)) != nullptr)
            return err;
        if ((err = output_numberspace(0, psWS)) != nullptr)
            return err;
    }

    if ((err = output_immstring("cm\n", psWS)) != nullptr)
        return err;
    if ((err = output_immstring("/Im", psWS)) != nullptr)
        return err;
    if ((err = output_number((int32_t)imageRecord->objectId().value(), psWS)) != nullptr)
        return err;
    if ((err = output_immstring(" Do\nQ\n", psWS)) != nullptr)
        return err;

    return nullptr;
}
