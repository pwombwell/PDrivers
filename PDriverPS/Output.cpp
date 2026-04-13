#include "Core/PDriver.h"
#include "Core/Job.h"
#include "Core/Workspace.h"

#include "Output.h"

Output::Output(CoreWS& ws)
    : OutputBuffer(ws.currentws->jobhandle)
{ }

Output::Output(JobWS& job)
    : OutputBuffer(job.jobhandle)
{ }

