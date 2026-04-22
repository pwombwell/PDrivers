#ifndef PDRIVERPS_OUTPUT_H
#define PDRIVERPS_OUTPUT_H

#include "Common/OutputBuffer.h"

class CoreWS;
class JobWS;

class Output : public OutputBuffer
{
public:
    Output(JobWS& job);

    // PS-specific output handlers go in here.

private:
};

#endif
