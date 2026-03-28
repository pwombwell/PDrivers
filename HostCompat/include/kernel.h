#ifndef HOSTCOMPAT_KERNEL_H
#define HOSTCOMPAT_KERNEL_H

#ifndef __kernel_h
#define __kernel_h
#endif

#include <stdint.h>

typedef struct {
    int32_t errnum;
    char errmess[252];
} _kernel_oserror;

typedef struct {
    int32_t r[10];
} _kernel_swi_regs;

#endif
