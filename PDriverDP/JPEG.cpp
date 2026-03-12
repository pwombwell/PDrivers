#include "Core/PDriver.h"

#include "Colour.h"
#include "JobWS.h"
#include "Private.h"

#include "Core/Constants.h"
#include "Core/Device.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include "RLib/Error.h"

#include "swis.h"

#ifndef JPEG_Info
#define JPEG_Info 0x00049980
#endif
#ifndef JPEG_PlotTransformed
#define JPEG_PlotTransformed 0x00049984
#endif

static const int32_t kUnitScale[4] = {1, 1, 1, 1};

static _kernel_oserror* jpegInfoDimensions(const uint8_t* jpeg,
                                           uint32_t length,
                                           uint32_t* widthOut,
                                           uint32_t* heightOut,
                                           uint32_t* workspaceOut)
{
    uint32_t reason = 1;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t workspace = 0;
    _kernel_oserror* err = _swix(JPEG_Info,
                                 _INR(0, 2) | _OUT(2) | _OUT(3) | _OUT(6),
                                 reason,
                                 jpeg,
                                 length,
                                 &width,
                                 &height,
                                 &workspace);
    if (err == nullptr) {
        if (widthOut != nullptr)
            *widthOut = width;
        if (heightOut != nullptr)
            *heightOut = height;
        if (workspaceOut != nullptr)
            *workspaceOut = workspace;
    }
    return err;
}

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

static void jpegOffsetCoords(JobWS& jobWS,
                             int32_t& x,
                             int32_t& y)
{
    x = XScale(&jobWS, x) - (int32_t)jobWS.output().currentXOffset();
    y = YScale(&jobWS, y) - (int32_t)jobWS.output().currentYOffset();
}

static const int32_t* jpegResolveScaleBlock(const int32_t* scale)
{
    if (scale == nullptr || scale == (const int32_t *)(intptr_t)-1)
        return kUnitScale;

    return scale;
}

static void jpegBuildScaledDestination(JobWS& jobWS,
                                       uint32_t widthPixels,
                                       uint32_t heightPixels,
                                       int32_t x,
                                       int32_t y,
                                       const int32_t* scale,
                                       int32_t* destCoordsOut)
{
    uint32_t eigMask = (1u << jobWS.screenVars.currxeig) - 1u;
    int32_t right = x + jpegDivideOrIdentity((int32_t)widthPixels * scale[0] *
                                             ((scale[2] & (int32_t)eigMask) == 0 ?
                                                 1 :
                                                 (1 << jobWS.screenVars.currxeig)),
                                             ((scale[2] & (int32_t)eigMask) == 0) ?
                                                 (scale[2] >> jobWS.screenVars.currxeig) :
                                                 scale[2]);

    eigMask = (1u << jobWS.screenVars.curryeig) - 1u;
    int32_t top = y + jpegDivideOrIdentity((int32_t)heightPixels * scale[1] *
                                           ((scale[3] & (int32_t)eigMask) == 0 ?
                                               1 :
                                               (1 << jobWS.screenVars.curryeig)),
                                           ((scale[3] & (int32_t)eigMask) == 0) ?
                                               (scale[3] >> jobWS.screenVars.curryeig) :
                                               scale[3]);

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

_kernel_oserror* jpeg_ctrans_handle(void* outTableDescriptor,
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
        _kernel_oserror* err = rma_claim(32u * 1024u, table);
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

_kernel_oserror* jpeg_plotscaled(const uint8_t* jpeg,
                                 int32_t x,
                                 int32_t y,
                                 const int32_t* scale,
                                 uint32_t length,
                                 uint32_t flags,
                                 CoreWS& ws)
{
    (void)flags;
    JobWS& jobWS(toJobWS(*ws.currentws));
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t workspace = 0;
    _kernel_oserror* err = jpegInfoDimensions(jpeg, length, &width, &height,
                                              &workspace);
    if (err != nullptr)
        return err;

    if (ws.counting_pass != 0u) {
        if (workspace > ws.jpeg_maxmemory)
            ws.jpeg_maxmemory = workspace;
        return nullptr;
    }

    if ((ws.currentws->disabled & disabled_nullclip) != 0u)
        return nullptr;

    ws.jpeg_ctransflag = jpegNeedsColourTrans(jobWS);
    err = XJPEG_PDriverIntercept(ws.jpeg_ctransflag ? 2u : 0u);
    if (err != nullptr)
        return err;

    int32_t adjustedCoords[8];
    jpegBuildScaledDestination(jobWS,
                               width,
                               height,
                               x,
                               y,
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

_kernel_oserror* jpeg_plottransformed(const uint8_t* jpeg,
                                      uint32_t flags,
                                      const int32_t* matrixOrCoords,
                                      uint32_t length,
                                      CoreWS& ws)
{
    JobWS& jobWS(toJobWS(*ws.currentws));
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t workspace = 0;
    _kernel_oserror* err = jpegInfoDimensions(jpeg, length, &width, &height,
                                              &workspace);
    if (err != nullptr)
        return err;

    if (ws.counting_pass != 0u) {
        if (workspace > ws.jpeg_maxmemory)
            ws.jpeg_maxmemory = workspace;
        return nullptr;
    }

    if ((ws.currentws->disabled & disabled_nullclip) != 0u)
        return nullptr;

    ws.jpeg_ctransflag = jpegNeedsColourTrans(jobWS);
    err = XJPEG_PDriverIntercept(ws.jpeg_ctransflag ? 2u : 0u);
    if (err != nullptr)
        return err;

    if ((flags & 1u) != 0u) {
        int32_t adjustedCoords[8];
        for (int i = 0; i < 8; i += 2) {
            adjustedCoords[i] = matrixOrCoords[i];
            adjustedCoords[i + 1] = matrixOrCoords[i + 1];
            jpegOffsetCoords(jobWS, adjustedCoords[i], adjustedCoords[i + 1]);
        }

        err = _swix(JPEG_PlotTransformed,
                    _INR(0, 3),
                    jpeg,
                    flags,
                    adjustedCoords,
                    length);
    } else {
        int32_t adjustedMatrix[6];
        adjustedMatrix[0] = XScale(&jobWS, matrixOrCoords[0]);
        adjustedMatrix[1] = YScale(&jobWS, matrixOrCoords[1]);
        adjustedMatrix[2] = XScale(&jobWS, matrixOrCoords[2]);
        adjustedMatrix[3] = YScale(&jobWS, matrixOrCoords[3]);
        adjustedMatrix[4] = matrixOrCoords[4];
        adjustedMatrix[5] = matrixOrCoords[5];
        jpegOffsetCoords(jobWS, adjustedMatrix[4], adjustedMatrix[5]);

        err = _swix(JPEG_PlotTransformed,
                    _INR(0, 3),
                    jpeg,
                    flags,
                    adjustedMatrix,
                    length);
    }

    if (err != nullptr)
        return err;

    err = XJPEG_PDriverIntercept(1);
    ws.jpeg_ctransflag = false;
    return err;
}
