#include "PDumper.h"

#include "swis.h"

Error* PDumper::xlookupError(const Error* errBlock, const char* arg0)
{
    Error* translatedError = nullptr;
    Error* err = _swix(PDumper_LookupError, _INR(0,1) | _OUT(0),
                       errBlock, arg0, &translatedError);
    if (err != nullptr)
        return err;

    return translatedError;
}
