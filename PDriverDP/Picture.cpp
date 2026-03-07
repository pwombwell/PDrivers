#include "Core/PDriver.h"
#include "Picture.h"

#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/Workspace.h"

#include "RLib/Error.h"

/* Error block from assembler. */
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoIncludedFiles);

_kernel_oserror *picture_insert(int32_t handle,
                               const uint8_t *path,
                               int32_t bl_x, int32_t bl_y,
                               int32_t br_x, int32_t br_y,
                               int32_t tl_x, int32_t tl_y,
                               CoreWS& ws) {
    (void)handle;
    (void)path;
    (void)bl_x;
    (void)bl_y;
    (void)br_x;
    (void)br_y;
    (void)tl_x;
    (void)tl_y;
    return LookupError(ws, ErrorBlock_PrintNoIncludedFiles, "PDriverDP");
}
