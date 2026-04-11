#include "kernel.h"

#include "OSArgs.h"

#include "swis.h"

MyError OSArgs::xargs(Reason reason,
                     FileHandle file,
                     uint32_t value,
                     uint32_t& valueOut)
{
    return _swix(OS_Args, _INR(0,2) | _OUT(2),
                 reason, file, value, &valueOut);
}

MyError OSArgs::xargs(Reason reason, FileHandle file, uint32_t value)
{
    uint32_t ignored;
    return xargs(reason, file, value, ignored);
}

MyError OSArgs::xsetExtW(FileHandle file, int ext)
{
    return xargs(Reason_SetExt, file, ext);
}
