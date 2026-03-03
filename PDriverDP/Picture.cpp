#include "Core/PDriver.h"
#include "Picture.h"

#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/Workspace.h"

/* Error block from assembler. */
extern const _kernel_oserror ErrorBlock_PrintNoIncludedFiles;

extern CoreGlobalWorkspace *g_pdriverdp_core_ws;

_kernel_oserror *picture_insert(int32_t handle,
                               const uint8_t *path,
                               int32_t bl_x, int32_t bl_y,
                               int32_t br_x, int32_t br_y,
                               int32_t tl_x, int32_t tl_y,
                               CoreGlobalWorkspace *core_ws) {
    (void)handle;
    (void)path;
    (void)bl_x;
    (void)bl_y;
    (void)br_x;
    (void)br_y;
    (void)tl_x;
    (void)tl_y;
    if (core_ws) {
        return LookupError(core_ws,
                           &ErrorBlock_PrintNoIncludedFiles,
                           "PDriverDP");
    }
    if (g_pdriverdp_core_ws) {
        return LookupError(g_pdriverdp_core_ws,
                           &ErrorBlock_PrintNoIncludedFiles,
                           "PDriverDP");
    }
    return (_kernel_oserror *)&ErrorBlock_PrintNoIncludedFiles;
}
