#include "PDriver.h"

#include <stdlib.h>
#include <string.h>

static char* duplicateCString(const char* text)
{
    if (text == nullptr)
        return nullptr;

    size_t bytes = strlen(text) + 1;
    char* copy = (char*)malloc(bytes);
    if (copy != nullptr)
        memcpy(copy, text, bytes);

    return copy;
}

PDriverInfo::PDriverInfo(const PDriverInfo& rhs)
    : pixelResX(rhs.pixelResX)
    , pixelResY(rhs.pixelResY)
    , features(rhs.features)
    , printerName(duplicateCString(rhs.printerName))
    , htoneResX(rhs.htoneResX)
    , htoneResY(rhs.htoneResY)
    , printer(duplicateCString(rhs.printer))
{
}
