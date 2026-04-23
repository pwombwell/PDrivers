#ifndef HOSTCOMPAT_KERNEL_H
#define HOSTCOMPAT_KERNEL_H

#ifndef __kernel_h
#define __kernel_h
#endif

#include <stdint.h>

typedef struct _kernel_oserror {
    int32_t errnum;
    char errmess[252];
} _kernel_oserror;

typedef struct _kernel_swi_regs {
    int32_t r[10];
} _kernel_swi_regs;

#define _kernel_NONX 0x80000000
extern _kernel_oserror *_kernel_swi(int no, _kernel_swi_regs *in,
                                   _kernel_swi_regs *out);

#endif
