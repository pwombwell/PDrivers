#ifndef RLIB_OSARGS_H
#define RLIB_OSARGS_H

#include "RLib/RLib.h"

class OSArgs {
public:

enum Reason {
    Reason_ReadPtr         = 0,
    Reason_SetPtr          = 1,
    Reason_ReadExt         = 2,
    Reason_SetExt          = 3,
    Reason_ReadAllocation  = 4,
    Reason_ReadEOFStatus   = 5,
    Reason_Ensure          = 0xff
};

static MyError xargs(Reason reason,
                    FileHandle file,
                    uint32_t value,
                    uint32_t& valueOut);
static MyError xargs(Reason reason, FileHandle file, uint32_t value);
static MyError xsetExtW(FileHandle file, int ext);

};

#endif
