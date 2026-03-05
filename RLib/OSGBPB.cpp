#include "RLib.h"
#include "OSGBPB.h"

_kernel_oserror *OSGBPB::xwrite(FileHandle handle, const void *buffer, uint32_t length)
{
    return _swix(OS_GBPB, _INR(0,3), 2, handle, uint32_t(buffer), length);
}
