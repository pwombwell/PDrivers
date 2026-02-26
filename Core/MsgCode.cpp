#include "Core/MsgCode.h"

#include <string.h>

#include "Core/Constants.h"
#include "Core/OS.h"

/* SWI/system constants. */
extern const uint32_t ModHandReason_Claim;
extern const uint32_t ModHandReason_Free;
extern const uint32_t Service_PDriverGetMessages;
extern const uint32_t Service_Serviced;
extern const uint32_t ErrorNumber_MessageTrans_TokenNotFound;

static const char* kMessagesName = "Resources:$.Resources.PDrivers.Messages";

_kernel_oserror *OpenMessages(CoreGlobalWorkspace *core_ws)
{
    _kernel_oserror *err;
    SharedMessages *shared = core_ws->SharedMessages;

    if (!shared) {
        bool serviced;

        if ((err = XOS_ServicePDriverGetMessages(serviced, shared)) != nullptr)
            return err;

        if (serviced) {
            core_ws->SharedMessages = shared;
        } else {
            void *block = NULL;
            if ((err = rma_alloc(sizeof(MessageTransBlock), block)) != nullptr)
                return err;

            shared = (SharedMessages *)block;
            shared->count = 0;

            if ((err = XMessageTrans_OpenFile(shared, kMessagesName)) != nullptr) {
                rma_free(shared);
                return err;
            }

            core_ws->SharedMessages = shared;
        }
    }

    if (shared) {
        shared->count++;
    }

#if defined(PrivMessages)
    if (!core_ws->MessagesOpen)
        XMessageTrans_OpenFile(&core_ws->MessagesBlock, PrivMessages))
#endif

    return NULL;
}

void CloseMessages(CoreGlobalWorkspace *core_ws) {
    if (!core_ws) {
        return;
    }

    SharedMessages *shared = core_ws->SharedMessages;
    if (shared) {
        XMessageTrans_CloseFile(shared);

        if (shared->count > 0u)
            shared->count--;
        
        if (shared->count == 0u) {
            rma_free(shared);
            core_ws->SharedMessages = nullptr;
        }
    }

#if defined(PrivMessages)
    if (core_ws->MessagesOpen) {
        core_ws->MessagesOpen = false;
        XMessageTrans_CloseFile(core_ws->MessagesBlock);
    }
#endif
}

_kernel_oserror *LookupError(CoreGlobalWorkspace *core_ws,
                            const _kernel_oserror *err_block,
                            const char *param0) {
    if (!core_ws || !err_block) {
        return (_kernel_oserror *)err_block;
    }

    _kernel_oserror *err = OpenMessages(core_ws);
    if (err) {
        CloseMessages(core_ws);
        return (_kernel_oserror *)err_block;
    }

    uint32_t r0 = (uint32_t)(uintptr_t)err_block;
    uint32_t r1 = (uint32_t)(uintptr_t)core_ws->SharedMessages;
    uint32_t r2 = (uint32_t)(uintptr_t)&core_ws->error_buffer;
    uint32_t r3 = (uint32_t)sizeof(core_ws->error_buffer);
    uint32_t r4 = (uint32_t)(uintptr_t)param0;
    uint32_t r5 = 0;
    uint32_t r6 = 0;
    uint32_t r7 = 0;

    err = XMessageTrans_ErrorLookup(&r0, &r1, &r2, &r3,
                                    &r4, &r5, &r6, &r7);
    if (err) {
        CloseMessages(core_ws);
        return (_kernel_oserror *)err_block;
    }

    _kernel_oserror *result = (_kernel_oserror *)(uintptr_t)r0;

#if defined(PrivMessages)
    result->errnum == (int32_t)ErrorNumber_MessageTrans_TokenNotFound) {
    r0 = (uint32_t)(uintptr_t)err_block;
    r1 = (uint32_t)(uintptr_t)core_ws->MessagesBlock;
    err = XMessageTrans_ErrorLookup(&r0, &r1, &r2, &r3,
                                    &r4, &r5, &r6, &r7);
    if (!err) {
        result = (_kernel_oserror *)(uintptr_t)r0;
    }
#else
    if (result->errnum == (int32_t)ErrorNumber_MessageTrans_TokenNotFound) {
        result = (_kernel_oserror *)err_block;
    }
#endif

    CloseMessages(core_ws);
    return result;
}

_kernel_oserror *LookupSingle(CoreGlobalWorkspace *core_ws,
                             const _kernel_oserror *err_block) {
    return LookupError(core_ws, err_block, NULL);
}

_kernel_oserror *LookupToken(CoreGlobalWorkspace *core_ws,
                            const char *token,
                            const char **token_out,
                            uint32_t *len_out) {
    if (token_out) {
        *token_out = NULL;
    }
    if (len_out) {
        *len_out = 0;
    }
    if (!core_ws || !token) {
        return NULL;
    }

    _kernel_oserror *err = OpenMessages(core_ws);
    if (err) {
        CloseMessages(core_ws);
        return err;
    }

    uint32_t r0 = (uint32_t)(uintptr_t)core_ws->SharedMessages;
    uint32_t r1 = (uint32_t)(uintptr_t)token;
    uint32_t r2 = 0;
    uint32_t r3 = 0;
    uint32_t r4 = 0;
    uint32_t r5 = 0;
    uint32_t r6 = 0;
    uint32_t r7 = 0;

    err = XMessageTrans_Lookup(&r0, &r1, &r2, &r3,
                               &r4, &r5, &r6, &r7);

#if defined(PrivMessages)
    if (err && err->errnum == ErrorNumber_MessageTrans_TokenNotFound) {
        r1 = (uint32_t)(uintptr_t)core_ws->MessagesBlock;
        err = XMessageTrans_GSLookup(&r0, &r1, &r2, &r3,
                                     &r4, &r5, &r6, &r7);
    }
#endif

    if (!err) {
        if (token_out) {
            *token_out = (const char *)(uintptr_t)r2;
        }
        if (len_out) {
            *len_out = r3;
        }
    }

    CloseMessages(core_ws);
    return err;
}

void ServiceMessages(CoreGlobalWorkspace *core_ws,
                     uint32_t *r1,
                     uint32_t *r3) {
    if (!core_ws || !r1 || !r3) {
        return;
    }

    if (core_ws->SharedMessages != NULL) {
        *r1 = Service_Serviced;
        *r3 = (uint32_t)(uintptr_t)core_ws->SharedMessages;
    }
}
