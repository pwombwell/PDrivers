#include "PDriver.h"
#include "Error.h"

#include "Constants.h"
#include "Job.h"
#include "MsgCode.h"
#include "OS.h"
#include "Workspace.h"

#include "RLib/Error.h"

#include <string.h>

/* SWI/system constants. */
extern const uint32_t EscapeHandler;

/* Error blocks from assembly. */
DECLARE_INTERNAT_ERROR_BLOCK(Escape);

static const char s_cancelSuffixToken[] = "CanSuff";

class AutoCloseMessages {
public:
    AutoCloseMessages(CoreWS& ws) : m_ws(ws), m_open(false) { }
    ~AutoCloseMessages() {
        if (m_open) {
            CloseMessages(m_ws);
        }
    }
    _kernel_oserror* open() {
        _kernel_oserror* e = OpenMessages(m_ws);
        if (!e) m_open = true;
        return e;
    }

private:
    CoreWS& m_ws;
    bool    m_open;
};

// Subroutine to make a persistent error, normally adding a suffix.
_kernel_oserror* makepersistenterror(CoreWS& ws, Error* srcError)
{
    _kernel_oserror* err;
    CoreJobWS& job = *ws.currentws;

    // is there a pending persistent error? If yes, don't disturb it.
    if (job.persistenterror)
        return srcError;

    AutoCloseMessages msgs(ws);
    if ((err = msgs.open()) != nullptr)
        return err;

    const char* suffix;
    uint32_t suffixLen;
    if ((err = LookupToken(ws, s_cancelSuffixToken, suffix, suffixLen)) != nullptr)
        return err;

    // We want srcError's string to be copied and terminated with the
    // suffix that's " (print cancelled)" (by default). It it doesn't fit,
    // truncate srcError's string with ellipses, and ensure the suffix is
    // appended.
    //
    // eg:
    //   "Some Error." should be come "Some Error. (print cancelled)"
    //   "Truncated Error." should be come "Truncated Er... (print cancelled)"

    // Keep room for the looked-up suffix and the final terminator.
    const uint32_t errMessSize = sizeof(srcError->errmess);
    if (suffixLen >= errMessSize)
        return makepersistentnosuffix(ws, srcError);

    const uint32_t maxPrefixChars = errMessSize - suffixLen - 1;

    // Temporary prefix buffer. ARM version claimed from the RMA.
    char temp[sizeof(srcError->errmess)];
    uint32_t copied = 0u;
    while (copied < maxPrefixChars && srcError->errmess[copied] != '\0') {
        temp[copied] = srcError->errmess[copied];
        ++copied;
    }

    // Copy srcError's string to temp buffer, terminating if we reach either
    // the end of destination buffer, or '\0'.

    // The ARM original is broken - its clearly intended to copy to a max
    // size, but r3 is never modified. It only checks for '\0' so can overrun
    // both src and dst buffers when adding the ellipsis.

    const bool truncated = srcError->errmess[copied] != '\0';
    if (truncated) {
        // The ARM version appends four dots, because that's normal.
        if (maxPrefixChars >= 4u) {
            copied = maxPrefixChars;
            temp[copied - 4u] = '.';
            temp[copied - 3u] = '.';
            temp[copied - 2u] = '.';
            temp[copied - 1u] = '.';
        } else {
            copied = maxPrefixChars;
            for (uint32_t i = 0u; i < copied; ++i)
                temp[i] = '.';
        }
    }

    temp[copied] = '\0';

    #if Medusa
    _kernel_oserror& dst = ws.globalerrorbuffer;
#else
    _kernel_oserror& dst = job.errorbuffer.error;
#endif

    dst.errnum = srcError->errnum;
    int used = 0;
    if ((err = MessageTrans::xlookup(*ws.sharedMessages, s_cancelSuffixToken,
                                     dst.errmess, sizeof(dst.errmess),
                                     used, temp)) != nullptr)
        return err;

    job.persistenterror = 1u;
    return &dst;
}

_kernel_oserror *makepersistentnosuffix(CoreWS& ws,
                                       _kernel_oserror *err) {
    CoreJobWS *core_job_ws = ws.currentws;
    if (!err) {
        return nullptr;
    }

    if (core_job_ws->persistenterror != 0u) {
        return err;
    }

#if Medusa
    uint8_t *error_buffer = (uint8_t *)&ws.globalerrorbuffer;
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

_kernel_oserror* checkpersistenterror(CoreWS& ws)
{
    CoreJobWS* job = ws.currentws;

    if (!job->persistenterror)
        return nullptr;

#if Medusa
    return &ws.globalerrorbuffer;
#else
    return &job->errorbuffer.error;
#endif
}


_kernel_oserror *enableescapes(CoreWS& ws) {
    uint8_t depth = (uint8_t)(ws.escapedepth + 1u);
    ws.escapedepth = depth;
    if (depth != 1u) {
        return nullptr;
    }

    ws.passthrough = (uint8_t)Passthrough_Wrch;

    uint32_t r0 = 0xE5u;
    uint32_t r1 = 0u;
    uint32_t r2 = 0u;
    _kernel_oserror *err = XOS_Byte(&r0, &r1, &r2);
    if (err) {
        return err;
    }
    ws.oldescapestate = (uint8_t)r1;

    r0 = 0xE6u;
    r1 = 0u;
    r2 = 0u;
    err = XOS_Byte(&r0, &r1, &r2);
    if (err) {
        return err;
    }
    ws.oldescapeeffect = (uint8_t)r1;

    if ((err = changeEscapeHandler(ws.oldescapehandler)) != nullptr)
        return err;

    return nullptr;
}

_kernel_oserror* disableandcheckescapes(CoreWS& ws)
{
    uint8_t depth = (uint8_t)(ws.escapedepth - 1u);
    ws.escapedepth = depth;
    if (depth != 0u) {
        return nullptr;
    }

    ws.passthrough = 0u;

    uint32_t r0 = 0xE5u;
    uint32_t r1 = (uint32_t)ws.oldescapestate;
    uint32_t r2 = 0u;
    _kernel_oserror *err = XOS_Byte(&r0, &r1, &r2);
    if (err) {
        return err;
    }

    r0 = 0xE6u;
    r1 = (uint32_t)ws.oldescapeeffect;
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

    if ((err = restoreEscapeHandler(ws.oldescapehandler)) != nullptr)
        return err;

    if (escape_pending == 0u) {
        return nullptr;
    }

    return LookupSingle(ws, ErrorBlock_Escape);
}
