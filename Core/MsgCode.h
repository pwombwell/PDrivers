#ifndef CORE_MSGCODE_H
#define CORE_MSGCODE_H

#include <stdint.h>

#include "kernel.h"

class CoreGlobalWorkspace;

/* Internationalisation helpers (mirrors Core/MsgCode.s). */

/* Open and close the shared/private messages files. */
_kernel_oserror *OpenMessages(CoreGlobalWorkspace *core_ws);
void CloseMessages(CoreGlobalWorkspace *core_ws);

/* Lookup an error token with optional %0 substitution. */
_kernel_oserror *LookupError(CoreGlobalWorkspace *core_ws,
                            const _kernel_oserror *err_block,
                            const char *param0);

/* Lookup a token without substitution. */
_kernel_oserror *LookupSingle(CoreGlobalWorkspace *core_ws,
                             const _kernel_oserror *err_block);

/* Lookup a token string. Returns err on failure, else *token_out + *len_out. */
_kernel_oserror *LookupToken(CoreGlobalWorkspace *core_ws,
                            const char *token,
                            const char **token_out,
                            uint32_t *len_out);

/* Service handler for shared messages block. */
void ServiceMessages(CoreGlobalWorkspace *core_ws, uint32_t *r1, uint32_t *r3);

#endif
