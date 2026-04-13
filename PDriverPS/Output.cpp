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

// `output_immstring`
MyError Output::immstring(const char *s)
{
    MyError err = nullptr;

    while (*s && !err)
        err = bput(*s++);

    return err;
}

// `output_character`
MyError Output::character(char c)
{
    return bput(c);
}

MyError Output::bput(char c)
{
    append(c);

#if PSFlushAtEOL
    if (c != '\n' && col() < 90) {
#else
    if (col() < 90) {
#endif
        return nullptr;
    }

    return flush();
}
