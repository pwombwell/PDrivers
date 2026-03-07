#ifndef PDRIVERCAPTURE_JOBWS_H
#define PDRIVERCAPTURE_JOBWS_H

#include "PDriverCapture.h"

#include "Core/Job.h"

struct JobWS : public CoreJobWS
{
    UserRectangle* m_currentRect;
};

#endif
