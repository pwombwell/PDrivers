#ifndef CORE_MSGCODE_H
#define CORE_MSGCODE_H

class CoreWS;

/* Internationalisation helpers (mirrors Core/MsgCode.s). */

/* Open and close the shared/private messages files. */
_kernel_oserror *OpenMessages(CoreWS *core_ws);
void CloseMessages(CoreWS *core_ws);

/* Lookup an error token with optional %0 substitution. */
_kernel_oserror *LookupError(CoreWS *core_ws,
                            const _kernel_oserror *err_block,
                            const char *param0);

/* Lookup a token without substitution. */
_kernel_oserror *LookupSingle(CoreWS *core_ws,
                             const _kernel_oserror *err_block);

/* Lookup a token string. Returns err on failure, else *token_out + *len_out. */
_kernel_oserror *LookupToken(CoreWS *core_ws,
                            const char *token,
                            const char **token_out,
                            uint32_t *len_out);

/* Service handler for shared messages block. */
void ServiceMessages(CoreWS *core_ws, uint32_t *r1, uint32_t *r3);

#endif
