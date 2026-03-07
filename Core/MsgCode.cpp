#include "PDriver.h"
#include "MsgCode.h"

#include "OS.h"
#include "Workspace.h"

#include "RLib/Error.h"
#include "RLib/MessageTrans.h"

/* SWI/system constants. */
extern const uint32_t Service_Serviced;

static const char* const kMessagesName =
    "Resources:$.Resources.PDrivers.Messages";

_kernel_oserror* OpenMessages(CoreWS& ws)
{
    _kernel_oserror* err;
    SharedMessages* shared = ws.sharedMessages;

    if (!shared) {
        bool serviced = false;
        if ((err = XOS_ServicePDriverGetMessages(serviced, shared)) != nullptr)
            return err;

        if (!serviced || !shared) {
            void* block = nullptr;
            if ((err = rma_claim(sizeof(SharedMessages), block)) != nullptr)
                return err;

            shared = (SharedMessages*)block;
            shared->refCount = 0u;

            if ((err = MessageTrans::xopenFile(*shared, kMessagesName)) != nullptr) {
                rma_free(shared);
                return err;
            }
        }

        ws.sharedMessages = shared;
    }

    shared->refCount++;
    return nullptr;
}

void CloseMessages(CoreWS& ws)
{
    SharedMessages* shared = ws.sharedMessages;
    if (!shared || shared->refCount == 0u)
        return;

    shared->refCount--;
    if (shared->refCount != 0u)
        return;

    MessageTrans::xcloseFile(*shared);
    rma_free(shared);
    ws.sharedMessages = nullptr;
}

_kernel_oserror* LookupError(CoreWS& ws, const ErrorView& error,
                             const char* param0, const char* param1,
                             const char* param2, const char* param3)
{
    _kernel_oserror* err = OpenMessages(ws);
    if (err)
        return err;

    Error& translated = MessageTrans::xerrorLookup(error,
                                                   *ws.sharedMessages,
                                                   ws.error_buffer,
                                                   param0, param1,
                                                   param2, param3);

    CloseMessages(ws);
    return &translated;
}

_kernel_oserror* LookupSingle(CoreWS& ws, const ErrorView& token)
{
    return LookupError(ws, token, nullptr, nullptr, nullptr, nullptr);
}

_kernel_oserror* LookupToken(CoreWS& ws, const char* token,
                             const char*& result, uint32_t& resultLen)
{
    _kernel_oserror* err = OpenMessages(ws);
    if (err)
        return err;

    err = MessageTrans::xlookup(*ws.sharedMessages, token, result, resultLen);
    CloseMessages(ws);

    return err;
}

void ServiceMessages(CoreWS& ws, uint32_t *r1, uint32_t *r3)
{
    if (r3)
        *r3 = (uint32_t)(uintptr_t)ws.sharedMessages;

    if (r1 && ws.sharedMessages)
        *r1 = Service_Serviced;
}
