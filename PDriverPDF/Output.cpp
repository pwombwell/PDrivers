#include "Core/PDriver.h"
#include "Output.h"

#include "GlobalWS.h"
#include "JobWS.h"

#include "RLibX/OSArgs.h"

Output::Output(PDriverWS& ws)
    : OutputBuffer(ws.currenthandle)
{
}

Output::Output(JobWS& job)
    : OutputBuffer(job.jobhandle)
{
}

MyError Output::filePosition(uint32_t& position)
{
    MyError err = flush();
    if (err)
        return err;

    return OSArgs::xargs(OSArgs::Reason_ReadPtr, file(), 0, position);
}
