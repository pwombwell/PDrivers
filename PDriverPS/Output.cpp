#include "Core/PDriver.h"
#include "Output.h"

#include "JobWS.h"

#include "Core/Job.h"

Output::Output(JobWS& job)
    : OutputBuffer(job.jobhandle)
{
}
