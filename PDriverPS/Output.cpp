#include "Core/PDriver.h"
#include "Core/Job.h"
#include "Core/Workspace.h"

#include "Output.h"

Output::Output(CoreWS& ws)
    : OutputBuffer(ws.currenthandle)
{ }

Output::Output(JobWS& job)
    : OutputBuffer(job.jobhandle)
{ }

