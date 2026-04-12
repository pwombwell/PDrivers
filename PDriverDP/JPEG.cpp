#include "kernel.h"
#include "Core/PDriver.h"

#include "Colour.h"
#include "JobWS.h"
#include "Private.h"

#include "Core/Constants.h"
#include "Core/Device.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include "RLib/OS/Error.h"

#include "swis.h"

#ifndef JPEG_Info
#define JPEG_Info 0x00049980
#endif
#ifndef JPEG_PlotTransformed
#define JPEG_PlotTransformed 0x00049984
#endif

static int32_t jpegDivideOrIdentity(int32_t dividend,
                                    int32_t divisor)
{
    if (divisor == 0)
        return dividend;

    return Divide(dividend, divisor);
}

static void jpegScaleCoords(JobWS& jobWS,
                            int32_t& x,
                            int32_t& y)
{
    x = (XScale(&jobWS, x << 8) - (int32_t)jobWS.output().currentXOffset()) >> 8;
    y = (YScale(&jobWS, y << 8) - (int32_t)jobWS.output().currentYOffset()) >> 8;
}

static Base::Fixed<16> jpegAxisScale(const JobWS& job, bool xAxis)
{
    Base::Fixed<16> scale = xAxis
        ? job.output().currentXScaleNEW()
        : job.output().currentYScaleNEW();

    int64_t raw = (int64_t)scale.raw() * 2;
    raw = raw >= 0 ? (raw + 90) / 180 : -((-raw + 90) / 180);
    return Base::Fixed<16>::fromRaw((int32_t)raw);
}

static Point<int32_t> jpegOffsetCoords(Point<Draw::Unit> p, JobWS& job)
{
    return Point<int32_t>(XScale(&job, p.x.raw()) -
                              (int32_t)job.output().currentXOffset(),
                          YScale(&job, p.y.raw()) -
                              (int32_t)job.output().currentYOffset());
}

static Sprite::ScaleFactor jpegResolveScaleBlock(const Sprite::ScaleFactor* scale)
{
    if (scale == nullptr || scale == (const Sprite::ScaleFactor *)(intptr_t)-1) {
        Sprite::ScaleFactor unit = { 1, 1, 1, 1 };
        return unit;
    }

    return *scale;
}

static void jpegBuildScaledDestination(JobWS& jobWS,
                                       uint32_t widthPixels,
                                       uint32_t heightPixels,
                                       int32_t x,
                                       int32_t y,
                                       const Sprite::ScaleFactor& scale,
                                       int32_t* destCoordsOut)
{
    uint32_t eigMask = (1u << jobWS.screenVars.currxeig) - 1u;
    int32_t right = x + jpegDivideOrIdentity((int32_t)widthPixels *
                                             (int32_t)scale.multiplierX *
                                             (((int32_t)scale.divisorX & (int32_t)eigMask) == 0 ?
                                                 1 :
                                                 (1 << jobWS.screenVars.currxeig)),
                                             (((int32_t)scale.divisorX & (int32_t)eigMask) == 0) ?
                                                 ((int32_t)scale.divisorX >> jobWS.screenVars.currxeig) :
                                                 (int32_t)scale.divisorX);

    eigMask = (1u << jobWS.screenVars.curryeig) - 1u;
    int32_t top = y + jpegDivideOrIdentity((int32_t)heightPixels *
                                           (int32_t)scale.multiplierY *
                                           (((int32_t)scale.divisorY & (int32_t)eigMask) == 0 ?
                                               1 :
                                               (1 << jobWS.screenVars.curryeig)),
                                           (((int32_t)scale.divisorY & (int32_t)eigMask) == 0) ?
                                               ((int32_t)scale.divisorY >> jobWS.screenVars.curryeig) :
                                               (int32_t)scale.divisorY);

    jpegScaleCoords(jobWS, right, top);
    right >>= bufferpix_l2size;
    right <<= (8 + bufferpix_l2size);
    top >>= bufferpix_l2size;
    top <<= (8 + bufferpix_l2size);

    destCoordsOut[2] = right;
    destCoordsOut[4] = right;
    destCoordsOut[1] = top;
    destCoordsOut[3] = top;

    jpegScaleCoords(jobWS, x, y);
    x >>= bufferpix_l2size;
    x <<= (8 + bufferpix_l2size);
    y >>= bufferpix_l2size;
    y <<= (8 + bufferpix_l2size);

    destCoordsOut[0] = x;
    destCoordsOut[6] = x;
    destCoordsOut[7] = y;
    destCoordsOut[5] = y;
}

static bool jpegNeedsColourTrans(const JobWS& jobWS)
{
    return jobWS.config().stripType() <= 2;
}

MyError jpeg_ctrans_handle(void* outTableDescriptor,
                                    CoreWS& ws)
{
    JobWS& jobWS(toJobWS(*ws.currentws));
    uint32_t type = 0;

    if (jobWS.config().stripType() <= 1)
        type = 1;
    else if (jobWS.config().stripType() == 2)
        type = 2;
    else
        return nullptr;

    if (jobWS.colourTrans32K.entries() == nullptr) {
        void* table = nullptr;
        MyError err = rma_claim(32u * 1024u, table);
        if (err != nullptr)
            return err;

        jobWS.colourTrans32K.init32K((uint8_t*)table);
        jobWS.colourTrans32K_4 = 0;
    }

    if (jobWS.colourTrans32K_4 != type) {
        uint8_t* entries = jobWS.colourTrans32K.entries();
        for (int32_t value = (32 * 1024) - 1; value >= 0; --value) {
            uint32_t r = (uint32_t)((value >> 0) & 0x1Fu);
            uint32_t g = (uint32_t)((value >> 5) & 0x1Fu);
            uint32_t b = (uint32_t)((value >> 10) & 0x1Fu);

            r = (r << 3) | (r >> 2);
            g = (g << 3) | (g >> 2);
            b = (b << 3) | (b >> 2);

            uint32_t bbGGRR00 = (b << 24) | (g << 16) | (r << 8);
            if (type == 1) {
                uint32_t grey = (r * 5u) + (g * 9u) + (b * 2u);
                grey >>= 4;
                bbGGRR00 = (grey << 24) | (grey << 16) | (grey << 8);
            }

            entries[value] = colour_rgbtopixval(bbGGRR00, ws);
        }

        jobWS.colourTrans32K_4 = type;
    }

    uint32_t* outWords = (uint32_t*)outTableDescriptor;
    const uint32_t* inWords = (const uint32_t*)(const void*)&jobWS.colourTrans32K;
    outWords[0] = inWords[0];
    outWords[1] = inWords[1];
    outWords[2] = inWords[2];
    return nullptr;
}

MyError jpeg_plotscaled(const uint8_t* jpeg,
                        uint32_t length,
                        uint32_t flags,
                        OS::Unit x,
                        OS::Unit y,
                        const Sprite::ScaleFactor* scale,
                        CoreWS& ws)
{
    MyError err;
    JobWS& jobWS(toJobWS(*ws.currentws));

    JPEG::Info info;
    if ((err = info.parse(jpeg, length)) != nullptr)
        return err;

    if (ws.counting_pass != 0u) {
        if (info.workspace() > ws.jpeg_maxmemory)
            ws.jpeg_maxmemory = info.workspace();
        return nullptr;
    }

    if ((ws.currentws->disabled & Disabled_NullClip) != 0u)
        return nullptr;

    ws.jpeg_ctransflag = jpegNeedsColourTrans(jobWS);
    err = XJPEG_PDriverIntercept(ws.jpeg_ctransflag ? 2u : 0u);
    if (err != nullptr)
        return err;

    int32_t adjustedCoords[8];
    jpegBuildScaledDestination(jobWS,
                               info.width(), info.height(),
                               x.raw(),
                               y.raw(),
                               jpegResolveScaleBlock(scale),
                               adjustedCoords);

    err = _swix(JPEG_PlotTransformed,
                _INR(0, 3),
                jpeg,
                1u,
                adjustedCoords,
                length);
    if (err != nullptr)
        return err;

    err = XJPEG_PDriverIntercept(1);
    ws.jpeg_ctransflag = false;
    return err;
}

static bool skip(const JPEG::Info& info, CoreWS& ws)
{
    if (ws.counting_pass) {
        if (info.workspace() > ws.jpeg_maxmemory)
            ws.jpeg_maxmemory = info.workspace();
        return true;
    }

    if (!!(ws.currentws->disabled & Disabled_NullClip))
        return true;

    return false;
}

static MyError commonPrologue(CoreWS& ws)
{
    MyError err;
    JobWS& job = (JobWS&)*ws.currentws;

    ws.jpeg_ctransflag = jpegNeedsColourTrans(job);
    if ((err = XJPEG_PDriverIntercept(ws.jpeg_ctransflag ? 2u : 0u)) != nullptr)
        return err;

    return nullptr;
}

// Device.h entry point.
MyError jpeg_plottransformed(const uint8_t* jpeg, uint32_t length,
                             const Draw::Matrix& matrix, CoreWS& ws)
{
    MyError err;
    JobWS& job(toJobWS(*ws.currentws));

    JPEG::Info info;
    if ((err = info.parse(jpeg, length)) != nullptr)
        return err;

    if (skip(info, ws))
        return nullptr;

    if ((err = commonPrologue(ws)) != nullptr)
        return err;

    Draw::Matrix adjustedMatrix = matrix;

    // OS to pixels. Multiply by bufferpix_l2size. We copy the ARM original
    // that does this after the scaling, so loses precision.
    adjustedMatrix.scaleX(jpegAxisScale(job, true));
    adjustedMatrix.scaleY(jpegAxisScale(job, false));

    adjustedMatrix.translate(-job.output().currentOffset());

    err = _swix(JPEG_PlotTransformed,
                _INR(0, 3),
                jpeg,
                0, // matrix
                &adjustedMatrix,
                length);
    if (err != nullptr)
        return err;

    err = XJPEG_PDriverIntercept(1);
    ws.jpeg_ctransflag = false;
    return err;
}

// Device.h entry point.
MyError jpeg_plottransformed(const uint8_t* jpeg, uint32_t length,
                             const Sprite::Coords& coords,
                             CoreWS& ws)
{
    MyError err;
    JobWS& job(toJobWS(*ws.currentws));

    JPEG::Info info;
    if ((err = info.parse(jpeg, length)) != nullptr)
        return err;

    if (skip(info, ws))
        return nullptr;

    if ((err = commonPrologue(ws)) != nullptr)
        return err;

    Point<int32_t> scaledCoords[4] = {
        jpegOffsetCoords(coords[0], job),
        jpegOffsetCoords(coords[1], job),
        jpegOffsetCoords(coords[2], job),
        jpegOffsetCoords(coords[3], job)
    };

    err = _swix(JPEG_PlotTransformed,
                _INR(0, 3),
                jpeg,
                1u<<1, // coords
                &scaledCoords,
                length);
    if (err != nullptr)
        return err;

    err = XJPEG_PDriverIntercept(1);
    ws.jpeg_ctransflag = false;
    return err;
}
