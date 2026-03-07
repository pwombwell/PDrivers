#ifndef CORE_MSGCODE_H
#define CORE_MSGCODE_H

class CoreWS;
class ErrorView;

/* Internationalisation helpers (mirrors Core/MsgCode.s). */

/* Open and close the shared/private messages files. */
_kernel_oserror *OpenMessages(CoreWS& ws);
void CloseMessages(CoreWS& ws);

/* Lookup an error token with optional %0 substitution. */
_kernel_oserror *LookupError(CoreWS& ws, const ErrorView& error,
                             const char* param0 = nullptr,
                             const char* param1 = nullptr,
                             const char* param2 = nullptr,
                             const char* param3 = nullptr);

/* Lookup a token without substitution. */
_kernel_oserror *LookupSingle(CoreWS& ws, const ErrorView& token);

/* Lookup a token string. */
_kernel_oserror *LookupToken(CoreWS& ws, const char* token,
                             const char*& result, uint32_t& resultLen);

/* Service handler for shared messages block. */
void ServiceMessages(CoreWS& ws, uint32_t *r1, uint32_t *r3);

#endif
