#include "Core/PDriver.h"
#include "ScreenDump.h"

#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/Workspace.h"

/* Error block from assembler. */
extern const _kernel_oserror ErrorBlock_PrintNoScreenDump;

extern CoreGlobalWorkspace *g_pdriverdp_core_ws;

_kernel_oserror *screendump_dump(int32_t handle) {
    (void)handle;
    if (g_pdriverdp_core_ws) {
        return LookupError(g_pdriverdp_core_ws,
                           &ErrorBlock_PrintNoScreenDump,
                           "PDriverDP");
    }
    return (_kernel_oserror *)&ErrorBlock_PrintNoScreenDump;
}
