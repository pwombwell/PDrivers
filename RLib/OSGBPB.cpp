#include "swis.h"

#include "RLib.h"
#include "OSGBPB.h"

Error* OSGBPB::xwrite(FileHandle file, const void* data, uint32_t size,
                      uint32_t& unwritten)
{
    return _swix(OS_GBPB, _INR(0,3)|_OUT(3),
                 2, file, uint32_t(data), size, unwritten);
}
