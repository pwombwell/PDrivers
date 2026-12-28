#include "swis.h"
#include "cmhg.h"

#include "EscapeState.h"
#include "InterceptManager.h"
#include "MsgCode.h"
#include "OS.h"
#include "Workspace.h"

#include "RLib/OS/CharInput.h"
#include "RLibX/OSByte.h"

static const uint32_t OSChangeEnvironment_EscapeHandler = 9u;

_kernel_oserror* escape_handler_handler(_kernel_swi_regs *r, void *pw)
{
    // Do nothing.
    return nullptr;
}

// `enableescapes`
// Subroutine to set up to pass OS_WriteC's through and then enable ESCAPEs.
//   These effects only happen if there have been equal numbers of calls to
// 'enableescapes' and 'disableandcheckescapes' before this call. But note
// that the nesting counter is only a byte, so don't nest things badly!
MyError EscapeState::enable()
{
    if (++m_depth != 1)
        return nullptr;

    MyError err;
    InterceptManager& mgr(CoreWS::instance().interceptMgr());

    mgr.setPassthrough(Passthrough_Wrch);

    if ((err = OSByte::osbyte1(OSByte::Var_EscapeState, 0, 0, m_oldState)) != nullptr)
        goto failPassthrough;

    if ((err = OSByte::osbyte1(OSByte::Var_EscapeEffects, 0, 0, m_oldEffect)) != nullptr)
        goto failState;

    // Replace the current escape handler with one that does nothing since
    // we arrange to return escapes as a synchronous error.
    if ((err = _swix(OS_ChangeEnvironment, _INR(0,3)|_OUTR(1,3),
                     OSChangeEnvironment_EscapeHandler,
                     &escape_handler, 0, 0,
                     &m_previous.address,
                     &m_previous.r12,
                     &m_previous.buffer)) != nullptr)
        goto failEffects;

    return nullptr;

failEffects:
    OSByte::write(OSByte::Var_EscapeEffects, m_oldEffect);

failState:
    OSByte::write(OSByte::Var_EscapeState, m_oldState);

failPassthrough:
    mgr.setPassthrough(Passthrough_None);

    m_depth = 0;

    return err;
}

static void preserveError(MyError& savedErr, MyError err)
{
    static OS::ErrorBlock errorBlock;

    if (err && !savedErr) {
        errorBlock.copyFrom(*err.header());
        savedErr = errorBlock;
    }
}

// `disableandcheckescapes`
// Subroutine to set up to intercept OS_WriteC's, then disable ESCAPEs, then
// if an ESCAPE condition has occurred, acknowledge it and generate an ESCAPE
// error. If no ESCAPE condition has occurred, any error state present when
// the routine was called is preserved.
//   These effects only happen if there has been one more call to
// 'enableescapes' than to 'disableandcheckescapes' before this call. But
// note that the nesting counter is only a byte, so don't nest things badly!
MyError EscapeState::disableAndCheck(MyError err)
{
    if (--m_depth != 0)
        return err;

    // Preserve any incoming error across the following SWIs.
    // This will include any escape errors that we generated during printing.
    MyError savedErr;

    preserveError(savedErr, err);

    InterceptManager& mgr(CoreWS::instance().interceptMgr());
    mgr.setPassthrough(Passthrough_None);

    uint8_t escPending;

    // Any error on entry is returned in preference to these.
    preserveError(savedErr, OSByte::write(OSByte::Var_EscapeState, m_oldState));

    preserveError(savedErr, OSByte::write(OSByte::Var_EscapeEffects, m_oldEffect));

    preserveError(savedErr, OSByte::osbyte1(OSByte::Op_AcknowledgeEscape, 0, 0, escPending));

    // Restore old escape handler
    preserveError(savedErr, _swix(OS_ChangeEnvironment, _INR(0,3),
                                  OSChangeEnvironment_EscapeHandler,
                                  m_previous.address,
                                  m_previous.r12,
                                  m_previous.buffer));

    // If there was an error on entry, or during state restoration, return that
    // as it could be more interesting than an escape (though, it could well
    // have been an escape).
    if (savedErr)
        return savedErr;

    if (escPending)
        return m_msgCode.lookupError(ErrorBlock_Escape);

    return nullptr;
}

MyError
EscapeState::checkEscape()
{
    // `readescapestate`
    // Subroutine to do an OS_ReadEscapeState and dump 0 or 1 at &100000
    // depending on the result.

    bool escaped = OS::readEscapeState();

#if PSDebugEscapes
    volatile uint32_t* debug_ptr = (volatile uint32_t*)(uintptr_t)0x100000;
    *debug_ptr = (escaped) ? 1u : 0u;
#endif

    if (escaped)
        return CoreWS::instance().messages.lookupError(ErrorBlock_Escape);

    return nullptr;
}
