#include "Core/PDriver.h"
#include "Output.h"

#include "JobWS.h"

#include "Core/Job.h"
#include "Core/Workspace.h"

Output::Output(CoreWS& ws)
    : OutputBuffer(ws.currentJob()->jobhandle)
{
}

Output::Output(JobWS& job)
    : OutputBuffer(job.jobhandle)
{
}
