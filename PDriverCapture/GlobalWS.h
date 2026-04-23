#ifndef PDRIVERCAPTURE_GLOBALWS_H
#define PDRIVERCAPTURE_GLOBALWS_H

#include "PDriverCapture.h"

#include "Core/Workspace.h"

class PDriverWS : public CoreWS
{
public:
    static PDriverWS& instance();

    PDriverWS(void* pw)
        : CoreWS(pw)
        , m_captureSequence(0)
    {}

    uint32_t m_captureSequence;
};

#endif
