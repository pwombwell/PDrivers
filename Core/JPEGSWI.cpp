#include "kernel.h"

#include "PDriver.h"
#include "cmhg.h"

#include "Device.h"
#include "Job.h"
#include "MsgCode.h"
#include "Workspace.h"

#ifndef JPEG_Info
#define JPEG_Info 0x00049980
#endif
#ifndef JPEG_PlotScaled
#define JPEG_PlotScaled 0x00049982
#endif
#ifndef JPEG_PlotFileScaled
#define JPEG_PlotFileScaled 0x00049983
#endif
#ifndef JPEG_PlotTransformed
#define JPEG_PlotTransformed 0x00049984
#endif
#ifndef JPEG_PlotFileTransformed
#define JPEG_PlotFileTransformed 0x00049985
#endif

static void jpegTransformOffset(const CoreWS& ws, int32_t& x, int32_t& y)
{
    const CoreJobWS& jobWS = *ws.currentws;

    x += (jobWS.origin.x.raw() << 8);
    y += (jobWS.origin.y.raw() << 8);
    x -= (jobWS.usersoffset.x.raw() << 8);
    y -= (jobWS.usersoffset.y.raw() << 8);
}

// cmhg entry point.
extern "C" _kernel_oserror*
PDriver_JPEGSWI_Handler(int,
                        _kernel_swi_regs* regs,
                        void* pw)
{
    MyError err;
    CoreWS& ws = coreWs(pw);
    CoreJobWS* job = ws.currentws;
    uint32_t reason = regs->r[8];

    switch (reason) {

    case JPEG_PlotTransformed:
    {
        if (job != nullptr && (err = job->checkPersistentError()) != nullptr)
            return err.toKernelOSError();
    
        const uint8_t* jpeg = (const uint8_t*)(uintptr_t)regs->r[0];
        uint32_t flags = regs->r[1];
        const int32_t* matrixOrCoords = (const int32_t*)(uintptr_t)regs->r[2];
        uint32_t length = regs->r[3];

        if ((flags & 1u) != 0u) {
            int32_t adjustedCoords[8];

            for (int i = 0; i < 8; i += 2) {
                adjustedCoords[i + 0] = matrixOrCoords[i + 0];
                adjustedCoords[i + 1] = matrixOrCoords[i + 1];
                jpegTransformOffset(ws, adjustedCoords[i + 0], adjustedCoords[i + 1]);
            }

            err = jpeg_plottransformed(jpeg,
                                       flags,
                                       adjustedCoords,
                                       length,
                                       ws);
        } else {
            int32_t adjustedMatrix[6];

            for (int i = 0; i < 6; ++i) {
                adjustedMatrix[i] = matrixOrCoords[i];
            }

            jpegTransformOffset(ws, adjustedMatrix[4], adjustedMatrix[5]);

            err = jpeg_plottransformed(jpeg,
                                       flags,
                                       adjustedMatrix,
                                       length,
                                       ws);
        }

        if (err)
            return err.toKernelOSError();

        break;
    }

    case JPEG_PlotScaled:
    {
        if (job != nullptr && (err = job->checkPersistentError()) != nullptr)
            return err.toKernelOSError();

        err = jpeg_plotscaled((const uint8_t*)(uintptr_t)regs->r[0],
                              (int32_t)regs->r[1],
                              (int32_t)regs->r[2],
                              (const int32_t*)(uintptr_t)regs->r[3],
                              regs->r[4],
                              regs->r[5],
                              ws);
        if (err)
            return err.toKernelOSError();

        break;
    }

    default:
        // Original ARM doesn't fault unknown plot SWIs and just returns.
        break;
    case JPEG_PlotFileScaled:
    case JPEG_PlotFileTransformed:
    {
        if ((err = ws.messages.lookupSingle(ErrorBlock_PrintJPEGNoSupp)) != nullptr) {
            if (job != nullptr)
                err = job->makePersistentError(err, ws);
            return err.toKernelOSError();
        }
        break;
    }
    }

    ws.jpeg_ctransflag = false;
    return nullptr;
}
