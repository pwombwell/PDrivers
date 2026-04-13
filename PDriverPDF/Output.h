#ifndef PDRIVERPDF_OUTPUT_H
#define PDRIVERPDF_OUTPUT_H

#include "Common/OutputBuffer.h"

class JobWS;
class PDriverWS;

class Output : public OutputBuffer
{
public:
    Output(PDriverWS& ws);
    Output(JobWS& job);

    MyError filePosition(uint32_t& position);
};

#endif
