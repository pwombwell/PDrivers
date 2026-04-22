#ifndef PDRIVERPS_OUTPUT_H
#define PDRIVERPS_OUTPUT_H

#include "Common/OutputBuffer.h"
#include "Types.h"

#include "RLib/Draw.h"
#include "RLib/Geometry.h"
#include "RLibX/OS.h"

class CoreWS;
class JobWS;

using namespace riscos::Geometry;

class Output : public OutputBuffer
{
public:
    Output(JobWS& job);

    MyError writeCoord(int32_t value);
    MyError writeCoord(OS::Unit value);
    MyError writeCoord(OS::Millipoint value);
    MyError writeCoord(Draw::Unit value);
    MyError writeCoord(PS::Unit value);

    MyError writeCoordSpace(int32_t value);
    MyError writeCoordSpace(OS::Unit value);
    MyError writeCoordSpace(OS::Millipoint value);
    MyError writeCoordSpace(Draw::Unit value);
    MyError writeCoordSpace(PS::Unit value);

    MyError writeCoordPair(int32_t x, int32_t y);
    MyError writeCoordPair(OS::Millipoint x, OS::Millipoint y);
    MyError writeCoordPair(Point<OS::Unit> value);
    MyError writeCoordPair(Offset<OS::Unit> value);
    MyError writeCoordPair(Size<OS::Unit> value);
    MyError writeCoordPair(Point<Draw::Unit> value);
    MyError writeCoordPair(Point<PS::Unit> value);

private:
};

#endif
