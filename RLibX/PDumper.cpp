#include "kernel.h"

#include "PDumper.h"

#include "swis.h"

MyError PDumper::xlookupError(const MyError errBlock, const char* arg0)
{
    MyError translatedError = nullptr;
    MyError err = _swix(PDumper_LookupError, _INR(0,1) | _OUT(0),
                       errBlock, arg0, &translatedError);
    if (err != nullptr)
        return err;

    return translatedError;
}
