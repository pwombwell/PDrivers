#include "PDriver.h"
#include "Error.h"

#include "Constants.h"
#include "Job.h"
#include "MsgCode.h"
#include "OS.h"
#include "Workspace.h"

#include <string.h>

/* SWI/system constants. */
extern const uint32_t EscapeHandler;

/* Error blocks from assembly. */
extern const _kernel_oserror ErrorBlock_Escape;

static const char kCancelSuffixToken[] = "CanSuff";

_kernel_oserror *makepersistenterror(CoreGlobalWorkspace *core_ws,
                                    _kernel_oserror *err) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    if (!err) {
        return NULL;
    }

    if (core_job_ws->persistenterror != 0u) {
        return err;
    }

    const char *suffix = NULL;
    uint32_t suffix_len = 0;
    _kernel_oserror *lookup_err = LookupToken(core_ws,
                                             kCancelSuffixToken,
                                             &suffix,
                                             &suffix_len);
    if (lookup_err) {
        return lookup_err;
    }

#if Medusa
    uint8_t *error_buffer = (uint8_t *)&core_ws->globalerrorbuffer;
    uint32_t buffer_len = globalerrorbufferlen;
#else
    uint8_t *error_buffer = (uint8_t *)&core_job_ws->errorbuffer.error;
    uint32_t buffer_len = errorbufferlen;
#endif

    uint32_t temp_bytes = buffer_len - 4u;
    if (suffix_len >= temp_bytes) {
        temp_bytes = 0;
    } else {
        temp_bytes -= suffix_len;
    }
    if (temp_bytes > errorbufferlen) {
        temp_bytes = errorbufferlen;
    }

    char temp[errorbufferlen];
    const char *src = err->errmess;
    uint32_t max_copy = (temp_bytes > 3u) ? (temp_bytes - 3u) : 0u;
    uint32_t copied = 0;

    if (temp_bytes == 0u) {
        temp[0] = '\0';
    }

    while (copied < max_copy && src[copied] != '\0') {
        temp[copied] = src[copied];
        copied++;
    }

    if (src[copied] != '\0') {
        for (uint32_t i = 0; i < 4u && copied < temp_bytes; ++i) {
            temp[copied++] = '.';
        }
    }

    if (temp_bytes > 0u) {
        if (copied >= temp_bytes) {
            temp[temp_bytes - 1u] = '\0';
        } else {
            temp[copied] = '\0';
        }
    }

    _kernel_oserror *result = NULL;
    _kernel_oserror *open_err = OpenMessages(core_ws);
    if (!open_err) {
        memcpy(error_buffer, &err->errnum, sizeof(err->errnum));

        uint32_t r0 = (uint32_t)(uintptr_t)core_ws->SharedMessages;
        uint32_t r1 = (uint32_t)(uintptr_t)kCancelSuffixToken;
        uint32_t r2 = (uint32_t)(uintptr_t)(error_buffer + 4u);
        uint32_t r3 = buffer_len - 4u;
        uint32_t r4 = (uint32_t)(uintptr_t)temp;
        uint32_t r5 = 0;
        uint32_t r6 = 0;
        uint32_t r7 = 0;

        _kernel_oserror *lookup_err2 =
            XMessageTrans_Lookup(&r0, &r1, &r2, &r3, &r4, &r5, &r6, &r7);
        if (!lookup_err2) {
            core_job_ws->persistenterror = 1u;
            result = (_kernel_oserror *)(uintptr_t)error_buffer;
        } else {
            result = lookup_err2;
        }

        CloseMessages(core_ws);
    } else {
        result = open_err;
    }

    return result ? result : err;
}

_kernel_oserror *makepersistentnosuffix(CoreGlobalWorkspace *core_ws,
                                       _kernel_oserror *err) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    if (!err) {
        return NULL;
    }

    if (core_job_ws->persistenterror != 0u) {
        return err;
    }

#if Medusa
    uint8_t *error_buffer = (uint8_t *)&core_ws->globalerrorbuffer;
    uint32_t buffer_len = globalerrorbufferlen;
#else
    uint8_t *error_buffer = (uint8_t *)&core_job_ws->errorbuffer.error;
    uint32_t buffer_len = errorbufferlen;
#endif

    memcpy(error_buffer, &err->errnum, sizeof(err->errnum));

    char *dst = (char *)(error_buffer + 4u);
    const char *src = err->errmess;
    uint32_t max_copy = (buffer_len > 5u) ? (buffer_len - 5u) : 0u;
    uint32_t copied = 0;

    while (copied < max_copy && src[copied] != '\0') {
        dst[copied] = src[copied];
        copied++;
    }

    if (buffer_len > 4u) {
        if (copied >= max_copy) {
            dst[max_copy] = '\0';
        } else {
            dst[copied] = '\0';
        }
        error_buffer[buffer_len - 1u] = '\0';
    }

    core_job_ws->persistenterror = 1u;
    return (_kernel_oserror *)(uintptr_t)error_buffer;
}

_kernel_oserror *checkpersistenterror(CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    if (core_job_ws->persistenterror == 0)
        return NULL;

#if Medusa
    return &core_ws->globalerrorbuffer;
#else
    return &core_job_ws->errorbuffer.error;
#endif
}


_kernel_oserror *enableescapes(CoreGlobalWorkspace *core_ws) {
    uint8_t depth = (uint8_t)(core_ws->escapedepth + 1u);
    core_ws->escapedepth = depth;
    if (depth != 1u) {
        return NULL;
    }

    core_ws->passthrough = (uint8_t)passthrough_wrch;

    uint32_t r0 = 0xE5u;
    uint32_t r1 = 0u;
    uint32_t r2 = 0u;
    _kernel_oserror *err = XOS_Byte(&r0, &r1, &r2);
    if (err) {
        return err;
    }
    core_ws->oldescapestate = (uint8_t)r1;

    r0 = 0xE6u;
    r1 = 0u;
    r2 = 0u;
    err = XOS_Byte(&r0, &r1, &r2);
    if (err) {
        return err;
    }
    core_ws->oldescapeeffect = (uint8_t)r1;

    if ((err = changeEscapeHandler(core_ws->oldescapehandler)) != nullptr)
        return err;

    return NULL;
}

_kernel_oserror *disableandcheckescapes(CoreGlobalWorkspace *core_ws) {
    uint8_t depth = (uint8_t)(core_ws->escapedepth - 1u);
    core_ws->escapedepth = depth;
    if (depth != 0u) {
        return NULL;
    }

    core_ws->passthrough = 0u;

    uint32_t r0 = 0xE5u;
    uint32_t r1 = (uint32_t)core_ws->oldescapestate;
    uint32_t r2 = 0u;
    _kernel_oserror *err = XOS_Byte(&r0, &r1, &r2);
    if (err) {
        return err;
    }

    r0 = 0xE6u;
    r1 = (uint32_t)core_ws->oldescapeeffect;
    r2 = 0u;
    err = XOS_Byte(&r0, &r1, &r2);
    if (err) {
        return err;
    }

    r0 = 0x7Eu;
    err = XOS_Byte(&r0, &r1, &r2);
    if (err) {
        return err;
    }
    uint32_t escape_pending = r1;

    if ((err = restoreEscapeHandler(core_ws->oldescapehandler)) != nullptr)
        return err;

    if (escape_pending == 0u) {
        return NULL;
    }

    return LookupSingle(core_ws, &ErrorBlock_Escape);
}
