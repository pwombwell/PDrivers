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

    // Many of these can go in OutputBuffer to share.
    MyError immstring(const char *s);
    MyError character(char c);

private:
    MyError bput(char c);
};

#endif
