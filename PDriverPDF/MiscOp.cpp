#include "kernel.h"

#include "Core/PDriver.h"
#include "MiscOp.h"

#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/Workspace.h"

/* Device-specific MiscOp handling for the PostScript printer driver.
 * All requests are unsupported, so return the standard bad MiscOp error.
 */

/* Error block from assembler (defined in Core/SWIs.s). */
extern const _kernel_oserror ErrorBlock_PrintBadMiscOp;

_kernel_oserror *miscop_decode(uint32_t reason,
                              CoreGlobalWorkspace *core_ws,
                              _kernel_swi_regs *args) {
    (void)reason;
    (void)args;
    return LookupSingle(core_ws, &ErrorBlock_PrintBadMiscOp);
}
