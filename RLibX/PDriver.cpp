#include "kernel.h"

#include "PDriver.h"

#include "swis.h"

MyError PDriver::xmiscOp(uint32_t reason,
                        void* buffer,
                        uint32_t* sizeInOut,
                        uint32_t* handleInOut,
                        uint32_t* flagsInOut)
{
    uint32_t size = (sizeInOut != nullptr) ? *sizeInOut : 0;
    uint32_t handle = (handleInOut != nullptr) ? *handleInOut : 0;
    uint32_t flags = (flagsInOut != nullptr) ? *flagsInOut : 0;
    MyError err = _swix(PDriver_MiscOp, _INR(0,4) | _OUTR(2,4),
                       reason, buffer, size, handle, flags,
                       &size, &handle, &flags);
    if (err != nullptr)
        return err;

    if (sizeInOut != nullptr)
        *sizeInOut = size;
    if (handleInOut != nullptr)
        *handleInOut = handle;
    if (flagsInOut != nullptr)
        *flagsInOut = flags;
    return nullptr;
}
