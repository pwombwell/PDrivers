#ifndef PDRIVERPDF_OUTPUT_H
#define PDRIVERPDF_OUTPUT_H

#include "Common/OutputBuffer.h"

#include "RLib/Geometry.h"

class JobWS;
class PDriverWS;

using namespace riscos::Geometry;

class Output : public OutputBuffer
{
public:
    Output(PDriverWS& ws);
    Output(JobWS& job);

    MyError filePosition(uint32_t& position);

    MyError writeReal(int32_t numerator, int32_t denominator);
    MyError writeRGBcomponent(uint8_t v);
    MyError writeGrey(uint8_t grey);
    MyError writeRGB(uint32_t bbggrr00);

    MyError writeRect(const Rect<OS::Unit>& rect);
};

#endif
