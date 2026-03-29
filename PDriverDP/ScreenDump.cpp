#include "Core/PDriver.h"
#include "ScreenDump.h"

#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/Workspace.h"

#include "RLib/OS/Error.h"

extern CoreWS *g_pdriverdp_ws;

MyError screendump_dump(int32_t handle) {
    (void)handle;
    if (g_pdriverdp_ws)
        return g_pdriverdp_ws->messages.lookupError(ErrorBlock_PrintNoScreenDump, "PDriverDP");

    return ErrorBlock_PrintNoScreenDump;
}
