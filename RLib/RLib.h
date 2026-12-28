#ifndef RLIB_H
#define RLIB_H

#pragma once

#include "OS/Error.h"

#include <stddef.h>
#include <stdint.h>

typedef int32_t FileHandle;
typedef uint32_t FontHandle;

#if defined(__CC_NORCROFT)
#define nullptr 0
typedef int nullptr_t;
#ifndef INT64_MAX
typedef long long int64_t;
typedef unsigned long long uint64_t;
#endif
#endif // CC_NORCROFT

// ASSERT_RISCOS_BYTES and ASSERT_RISCOS_WORDS:
// Ensure the size of a struct/class matches the RISC OS API when compiling
//   to target RISC OS (eg. the SWI interface). The ifdefs should be
//   updated to include RISC OS 64.
//
// ASSERT_HOST_BYTES:
// Regardless of host, ensure a struct matches a given size. eg. ensure a
//   transform's size matches the size of int32_t[6], for delightful casting.
//
// ASSERT_HOST_MATCHES_WORDS:
// Ensure a struct's size on the host matches the size it would be on RISC OS.
// Needed for memory-mapped files. Not the best name, and not endian-safe.
#ifdef __NORCROFT
#define ASSERT_RISCOS_BYTES(Type, Size) static_assert(sizeof(Type) == (Size))
#define ASSERT_RISCOS_WORDS(Type, Size) static_assert(sizeof(Type) == (Size) * 4)
#define ASSERT_HOST_BYTES(Type, Size) ASSERT_RISCOS_BYTES((Type), (Size))
#define ASSERT_HOST_MATCHES_WORDS(Type, Size) ASSERT_RISCOS_WORDS((Type), (Size))
#else
#define ASSERT_RISCOS_BYTES(Type, Size)
#define ASSERT_RISCOS_WORDS(Type, Size)
#define ASSERT_HOST_BYTES(Type, Size) static_assert(sizeof(Type) == (Size))
#define ASSERT_HOST_MATCHES_WORDS(Type, Size) static_assert(sizeof(Type) == (Size) * 4)
#endif

// Not compatible with old versions of kernel.h
struct _kernel_oserror;

namespace riscos {

// Not sure this should be here.
template<typename T>
static const T& min(const T& x, const T& y) { return x < y ? x : y; }

} // namespace riscos

using namespace riscos;
using OS::MyError;

#endif
