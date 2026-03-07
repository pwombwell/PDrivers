#include "Core/PDriver.h"
#include "ScreenDump.h"

#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/Workspace.h"

#include "RLib/Error.h"

/* Error block from assembler. */
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoScreenDump);

extern CoreWS *g_pdriverdp_ws;

_kernel_oserror *screendump_dump(int32_t handle) {
    (void)handle;
    if (g_pdriverdp_ws) {
        return LookupError(*g_pdriverdp_ws, ErrorBlock_PrintNoScreenDump, "PDriverDP");
    }
    return (_kernel_oserror *)&ErrorBlock_PrintNoScreenDump;
}
