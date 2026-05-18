#ifndef RLIB_OS_ENV_H
#define RLIB_OS_ENV_H

#include "RLib/RLib.h"

namespace riscos {
namespace OS {

typedef void (*callbackFn)();

MyError addCallback(callbackFn fn, void* pw);

} } // namespace riscos::OS

#endif
