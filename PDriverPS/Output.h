#ifndef PDRIVERPS_OUTPUTBUFFER_H
#define PDRIVERPS_OUTPUTBUFFER_H

#include "Common/OutputBuffer.h"

class CoreWS;
class JobWS;

class Output : public OutputBuffer
{
public:
    Output(CoreWS& ws);
    Output(JobWS& job); // this seems the more sensible constructor.

    // PS-specific output handlers go in here.

private:
};

#endif
