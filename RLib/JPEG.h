#pragma once

#include "RLib.h"

struct JPEG
{
public:
    enum InfoFlags {
        InfoFlags_InfoMonochrome = 1u << 0,
        InfoFlags_InfoNoTrfm     = 1u << 1,
        InfoFlags_InfoDPIUnknown = 1u << 2
    };

    enum ScaleFlags {
        ScaleFlags_ScaleDithered           = 1u << 0,
        ScaleFlags_ScaleErrorDiffused      = 1u << 1,
        ScaleFlags_ScaleGivenColourMapping = 1u << 2,
        ScaleFlags_ScaleTranslucency       = 0xFF0u
    };

    enum PrintFlags {
        PrintFlags_Plotting      = 1u << 0,
        PrintFlags_UsingTransTab = 1u << 1
    };

    static Error* xinfoDimensions(const void* image,
                                  int size,
                                  InfoFlags& infoFlags,
                                  int& width,
                                  int& height,
                                  int& xdpi,
                                  int& ydpi,
                                  int& workspaceSize);
    static Error* xplotScaled(const void* image,
                              int x,
                              int y,
                              const int32_t* scale,
                              uint32_t length,
                              ScaleFlags flags);
    static Error* xpDriverIntercept(PrintFlags flags, PrintFlags* flagsOut);
};
