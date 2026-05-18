#include "Env.h"

#include "swis.h"

namespace riscos {
namespace OS {

MyError addCallback(callbackFn fn, void* pw)
{
    return _swix(OS_AddCallBack, _INR(0,1), fn, pw);
}

} } // namespace riscos::OS
