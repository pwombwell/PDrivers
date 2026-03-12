#include "PDriver.h"
#include "Error.h"

#include "Constants.h"
#include "Job.h"
#include "MsgCode.h"
#include "OS.h"
#include "Workspace.h"

#include "RLib/Error.h"
#include "RLib/OSByte.h"

#include <string.h>

/* SWI/system constants. */
extern const uint32_t EscapeHandler;

/* Error blocks from assembly. */
DECLARE_INTERNAT_ERROR_BLOCK(Escape, "Escape");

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
    uint32_t copied = 0;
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
        // The ARM version appends four dots, because that's what you do.
        if (maxPrefixChars >= 4) {
            copied = maxPrefixChars;
            temp[copied - 4] = '.';
            temp[copied - 3] = '.';
            temp[copied - 2] = '.';
            temp[copied - 1] = '.';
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

    job.persistenterror = true;

    return &dst;
}

_kernel_oserror* makepersistentnosuffix(CoreWS& ws,
                                       _kernel_oserror* err)
{
    CoreJobWS *core_job_ws = ws.currentws;
    if (!err)
        return nullptr;

    if (core_job_ws->persistenterror)
        return err;

#if Medusa
    _kernel_oserror* error_buffer = &ws.globalerrorbuffer;
#else
    _kernel_oserror* error_buffer = &core_job_ws->errorbuffer.error;
#endif

    error_buffer->errnum = err->errnum;

    char* dst = error_buffer->errmess;
    const char* src = err->errmess;
    uint32_t max_copy = sizeof(err->errmess) - 1;
    uint32_t copied = 0;

    while (copied < max_copy && src[copied] != '\0') {
        dst[copied] = src[copied];
        copied++;
    }

    if (copied >= max_copy)
        dst[max_copy] = '\0';
    else
        dst[copied] = '\0';

    error_buffer->errmess[sizeof(err->errmess) - 1] = '\0';

    core_job_ws->persistenterror = true;

    return error_buffer;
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

// Subroutine to set up to pass OS_WriteC's through and then enable ESCAPEs.
//   These effects only happen if there have been equal numbers of calls to
// 'enableescapes' and 'disableandcheckescapes' before this call. But note
// that the nesting counter is only a byte, so don't nest things badly!
_kernel_oserror *enableescapes(CoreWS& ws)
{
    _kernel_oserror* err;

    if (++ws.escapedepth != 1)
        return nullptr;

    ws.passthrough = (uint8_t)Passthrough_Wrch;

    if ((err = OSByte::osbyte1(OSByte::Var_EscapeState, 0, 0, ws.oldescapestate)))
        return err;

    if ((err = OSByte::osbyte1(OSByte::Var_EscapeEffects, 0, 0, ws.oldescapeeffect)))
        return err;

  	// Replace the current escape handler with one that does nothing (since
	// we are arranging things so we return escapes as a synchronous error)
    if ((err = changeEscapeHandler(ws.oldescapehandler)) != nullptr)
        return err;

    return nullptr;
}

// Subroutine to set up to intercept OS_WriteC's, then disable ESCAPEs, then
// if an ESCAPE condition has occurred, acknowledge it and generate an ESCAPE
// error. If no ESCAPE condition has occurred, any error state present when
// the routine was called is preserved.
//   These effects only happen if there has been one more call to
// 'enableescapes' than to 'disableandcheckescapes' before this call. But
// note that the nesting counter is only a byte, so don't nest things badly!
_kernel_oserror* disableandcheckescapes(CoreWS& ws)
{
    _kernel_oserror* err;

    ws.escapedepth--;
    if (ws.escapedepth != 0)
        return nullptr;

    ws.passthrough = 0;

    if ((err = OSByte::write(OSByte::Var_EscapeState, ws.oldescapestate)) != nullptr)
        return err;

    if ((err = OSByte::write(OSByte::Var_EscapeEffects, ws.oldescapeeffect)) != nullptr)
        return err;

    uint8_t escape_pending;
    if ((err = OSByte::osbyte1(OSByte::Op_AcknowledgeEscape, 0, 0, escape_pending)) != nullptr)
        return err;

    if ((err = restoreEscapeHandler(ws.oldescapehandler)) != nullptr)
        return err;

    if (!escape_pending)
        return nullptr;

    return LookupSingle(ws, ErrorBlock_Escape);
}

_kernel_oserror* pdriver_escape_error(void)
{
    return (_kernel_oserror*)ErrorBlock_Escape.view().toError();
}
