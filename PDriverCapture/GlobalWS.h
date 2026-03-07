#ifndef PDRIVERCAPTURE_GLOBALWS_H
#define PDRIVERCAPTURE_GLOBALWS_H

#include "PDriverCapture.h"

#include "Core/Workspace.h"

class PDriverWS : public CoreWS
{
public:
    uint32_t m_captureSequence;
};

#endif
