#include "Error.h"
#include "Core/Constants.h"

#include "../RLib.h"
#include "../MessageTrans.h"

namespace riscos { namespace OS {

static MAKE_INTERNAT_ERROR_BLOCK(HeapFail_Alloc, "OutOfMem");

MyError MyError::OOM()
{
    // FIXME: Should MessageTrans this.
    return ErrorBlock_HeapFail_Alloc.header;
}

void ErrorBlock::copyFrom(const ErrorHeader& src)
{
    header.errnum = src.errnum;

    const char* str = src.str();
    size_t i = 0;

    while (i < sizeof(errmess) - 1 && str[i] != '\0') {
        errmess[i] = str[i];
        ++i;
    }

    errmess[i] = '\0';
}

} // namespace riscos::OS
