#ifndef RLIB_H
#define RLIB_H

#pragma once

#ifndef __kernel_h
#include "kernel.h"
#endif

#include <stddef.h>
#include <stdint.h>

#include "FixedPoint.h"

#ifndef __kernel_h
typedef struct _kernel_oserror {
   int errnum;           /* error number */
   char errmess[252];    /* error message (zero terminated) */
} _kernel_oserror;
#endif

typedef _kernel_oserror Error;

typedef int32_t FileHandle;
typedef uint32_t FontHandle;

#if defined(__CC_NORCROFT)
#define nullptr 0
#ifndef INT64_MAX
typedef long long int64_t;
typedef unsigned long long uint64_t;
#endif
#endif // CC_NORCROFT

struct RLib { // struct for Norcroft, namespace for gcc
    template<typename T>
    static const T& min(const T& x, const T& y) { return x < y ? x : y; }
}; // namespace RLib

#endif