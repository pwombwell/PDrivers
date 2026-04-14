#include "PDriver.h"

struct PDriverInfo::PDriverInfo(const PDriverInfo& rhs)
{
    pixelResX = rhs.pixelResX;
    pixelResY = rhs.pixelResY;
    features  = rhs.features;
    htoneResX = rhs.htoneResX;
    htoneResY = rhs.htoneResY;

    // Silently igore OOM errors here - an empty string is harmless.
    if (rhs.printerName)
        printerName = strdup(rhs.printerName);

    if (rhs.printer)
        printer = strdup(rhs.printer);
}