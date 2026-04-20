#ifndef PDRIVERCAPTURE_JOBWS_H
#define PDRIVERCAPTURE_JOBWS_H

#include "PDriverCapture.h"

#include "Core/Job.h"

struct JobWS : public CoreJobWS
{
    JobWS(FileHandle file, bool illustration, CoreWS& ws)
        : CoreJobWS(file, illustration, ws)
        , m_currentRect(nullptr)
    {}

    UserRectangle* m_currentRect;
};

#endif
