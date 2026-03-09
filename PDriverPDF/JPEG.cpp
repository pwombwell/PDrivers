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

static _kernel_oserror *jpeg_output_realspace(int32_t handle,
                                             PDriverWS& psWS,
                                             int32_t numerator,
                                             int32_t denominator) {
    _kernel_oserror *err = output_real(numerator, denominator, psWS);
    if (err) {
        return err;
    }
    return output_character(' ', psWS);
}

static _kernel_oserror *jpeg_output_fixed16_16_space(int32_t handle,
                                                    PDriverWS& psWS,
                                                    int32_t value) {
    return jpeg_output_realspace(handle, psWS, value, 65536);
}

static _kernel_oserror *jpeg_output_fixed24_8_space(int32_t handle,
                                                   PDriverWS& psWS,
                                                   int32_t value) {
    return jpeg_output_realspace(handle, psWS, value, 256);
}

_kernel_oserror *jpeg_ctrans_handle(void) {
    return nullptr;
}

_kernel_oserror *jpeg_plotscaled(int32_t handle,
                                const uint8_t *jpeg,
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
    _kernel_oserror *err = nullptr;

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

    PdfImageColourSpace colourSpace = ((info_flags & 1u) != 0) ?
                                      PdfImageColourSpace_Gray :
                                      PdfImageColourSpace_Rgb;
    PdfImageRecord* imageRecord = nullptr;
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

_kernel_oserror *jpeg_plottransformed(int32_t handle,
                                     const uint8_t *jpeg,
                                     uint32_t flags,
                                     const int32_t *matrix_or_coords,
                                     uint32_t length,
                                     CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = nullptr;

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

    PdfImageColourSpace colourSpace = ((info_flags & 1u) != 0) ?
                                      PdfImageColourSpace_Gray :
                                      PdfImageColourSpace_Rgb;
    PdfImageRecord* imageRecord = nullptr;
    err = ps_job_ws->m_pdfDocument.registerImage(jpeg, length, width, height,
                                                 colourSpace, psWS, imageRecord);
    if (err) {
        return err;
    }

    err = output_immstring("q\n", psWS);
    if (err) {
        return err;
    }

    if ((flags & 1u) != 0u) {
        const int32_t *p = matrix_or_coords;
        int32_t x0 = p[0];
        int32_t y0 = p[1];
        int32_t x1 = p[2];
        int32_t y1 = p[3];
        int32_t x3 = p[6];
        int32_t y3 = p[7];

        int32_t a = x1 - x0;
        int32_t b = y1 - y0;
        int32_t c = x3 - x0;
        int32_t d = y3 - y0;
        int32_t e = x0;
        int32_t f = y0;

        if ((err = jpeg_output_fixed24_8_space(handle, psWS, a)) != nullptr)
            return err;
        if ((err = jpeg_output_fixed24_8_space(handle, psWS, b)) != nullptr)
            return err;
        if ((err = jpeg_output_fixed24_8_space(handle, psWS, c)) != nullptr)
            return err;
        if ((err = jpeg_output_fixed24_8_space(handle, psWS, d)) != nullptr)
            return err;
        if ((err = jpeg_output_fixed24_8_space(handle, psWS, e)) != nullptr)
            return err;
        if ((err = jpeg_output_fixed24_8_space(handle, psWS, f)) != nullptr)
            return err;
    } else {
        const int32_t *p = matrix_or_coords;
        if ((err = jpeg_output_fixed16_16_space(handle, psWS, p[0])) != nullptr)
            return err;
        if ((err = jpeg_output_fixed16_16_space(handle, psWS, p[1])) != nullptr)
            return err;
        if ((err = jpeg_output_fixed16_16_space(handle, psWS, p[2])) != nullptr)
            return err;
        if ((err = jpeg_output_fixed16_16_space(handle, psWS, p[3])) != nullptr)
            return err;
        if ((err = jpeg_output_fixed24_8_space(handle, psWS, p[4])) != nullptr)
            return err;
        if ((err = jpeg_output_fixed24_8_space(handle, psWS, p[5])) != nullptr)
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

        if ((err = jpeg_output_realspace(handle, psWS, 180, (int32_t)xdpi_scale)) != nullptr)
            return err;
        if ((err = output_numberspace(0, psWS)) != nullptr)
            return err;
        if ((err = output_numberspace(0, psWS)) != nullptr)
            return err;
        if ((err = jpeg_output_realspace(handle, psWS, 180, (int32_t)ydpi_scale)) != nullptr)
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
