#include "Core/PDriver.h"

#include "JobWS.h"
#include "PDriverPDF.h"
#include "Private.h"

#include "Core/Constants.h"
#include "Core/Device.h"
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
    JobWS& job = (JobWS&)*ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    (void)flags;
    MyError err = nullptr;

    if (ws.counting_pass != 0u)
        return nullptr;

    JPEG::Info info;
    if ((err = info.parse(jpeg, length)) != nullptr)
        return err;

    PDF::ImageRecord* imageRecord;
    imageRecord = job.m_pdfDocument.registerImage(jpeg, length, info);
    if (!imageRecord)
        return MyError::OOM();

    int32_t xmag = 1;
    int32_t ymag = 1;
    int32_t xdiv = 1;
    int32_t ydiv = 1;
    if (scale) {
        xmag = (int32_t)scale->multiplierX;
        ymag = (int32_t)scale->multiplierY;
        xdiv = (int32_t)scale->divisorX;
        ydiv = (int32_t)scale->divisorY;
    }

    int64_t scale_x = (int64_t)info.width() * xmag * (1 << job.screenVars.currxeig);
    int64_t scale_y = (int64_t)info.height() * ymag * (1 << job.screenVars.curryeig);
    scale_x = xdiv ? (scale_x / xdiv) : scale_x;
    scale_y = ydiv ? (scale_y / ydiv) : scale_y;

    int32_t draw_w = (int32_t)scale_x;
    int32_t draw_h = (int32_t)scale_y;
    int32_t draw_x = x.raw();
    int32_t draw_y = y.raw();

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

static MyError commonPrologue(const uint8_t* jpeg, uint32_t length, PDF::ImageRecord*& imageRecord, PDriverWS& ws)
{
    MyError err;
    JobWS& job = (JobWS&)*ws.currentws;

    JPEG::Info info;
    if ((err = info.parse(jpeg, length)) != nullptr)
        return err;

    imageRecord = job.m_pdfDocument.registerImage(jpeg, length, info);
    if (!imageRecord)
        return MyError::OOM();

    if ((err = output_immstring("q\n", ws)) != nullptr)
        return err;

    return nullptr;
}

static MyError commonEpilogue(PDF::ImageRecord& record, PDriverWS& ws)
{
    MyError err;

    if ((err = output_immstring("cm\n", ws)) != nullptr)
        return err;
    if ((err = output_immstring("/Im", ws)) != nullptr)
        return err;
    if ((err = output_number(record.objectId().value(), ws)) != nullptr)
        return err;
    if ((err = output_immstring(" Do\nQ\n", ws)) != nullptr)
        return err;

    return nullptr;
}

// Device.h entry point
MyError jpeg_plottransformed(const uint8_t* jpeg, uint32_t length,
                             const Draw::Matrix& matrix, CoreWS& ws)
{
    MyError err;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    PDF::ImageRecord* imageRecord;

    if (ws.counting_pass)
        return nullptr;

    if ((err = commonPrologue(jpeg, length, imageRecord, psWS)) != nullptr)
        return err;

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

    uint32_t dpiX = imageRecord->dpiX();
    uint32_t dpiY = imageRecord->dpiY();
    if (dpiX == 0u)
        dpiX = 180u;
    if (dpiY == 0u)
        dpiY = 180u;

    if ((err = jpeg_output_realspace(psWS, 180, dpiX)) != nullptr)
        return err;
    if ((err = output_numberspace(0, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(0, psWS)) != nullptr)
        return err;
    if ((err = jpeg_output_realspace(psWS, 180, dpiY)) != nullptr)
        return err;
    if ((err = output_numberspace(0, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(0, psWS)) != nullptr)
        return err;
    if ((err = output_immstring("cm\n", psWS)) != nullptr)
        return err;

    if ((err = output_numberspace(imageRecord->width(), psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(0, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(0, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(imageRecord->height(), psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(0, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(0, psWS)) != nullptr)
        return err;

    return commonEpilogue(*imageRecord, psWS);
}

// Device.h entry point
MyError jpeg_plottransformed(const uint8_t* jpeg, uint32_t length,
                             const Sprite::Coords& coords, CoreWS& ws)
{
    MyError err;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    PDF::ImageRecord* imageRecord;

    if (ws.counting_pass)
        return nullptr;

    if ((err = commonPrologue(jpeg, length, imageRecord, psWS)) != nullptr)
        return err;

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

    return commonEpilogue(*imageRecord, psWS);
}
