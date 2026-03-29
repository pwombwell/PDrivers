#ifndef ESCAPE_STATE_H
#define ESCAPE_STATE_H

#include <stdint.h>

#include "RLib/RLib.h"

class Interceptor;
class MsgCode;

// The old ESCAPE state (for transfer between 'enableescapes' and
// 'disableandcheckescapes').
class EscapeState {
public:
    EscapeState()
        : m_intercept(nullptr), m_msgCode(nullptr),
          m_depth(0), m_oldState(0), m_oldEffect(0) { }

    void bind(Interceptor& intercept, MsgCode& msgCode)
    {
        m_intercept = &intercept;
        m_msgCode = &msgCode;
    }

    void reset()
    {
        m_depth = 0;
        m_oldState = 0;
        m_oldEffect = 0;
        m_previous = EnvironmentHandler();
    }

    // Subroutine to set up to pass OS_WriteC's through and then enable ESCAPEs.
    //   These effects only happen if there have been equal numbers of calls to
    // 'enableescapes' and 'disableandcheckescapes' before this call. But note
    // that the nesting counter is only a byte, so don't nest things badly!
    MyError enable();

    // Subroutine to set up to intercept OS_WriteC's, then disable ESCAPEs, then
    // if an ESCAPE condition has occurred, acknowledge it and generate an ESCAPE
    // error. If no ESCAPE condition has occurred, any error state present when
    // the routine was called is preserved.
    //   These effects only happen if there has been one more call to
    // 'enableescapes' than to 'disableandcheckescapes' before this call. But
    // note that the nesting counter is only a byte, so don't nest things badly!
    MyError disableAndCheck();

private:
    Interceptor*        m_intercept;
    MsgCode*            m_msgCode;

    uint8_t             m_depth; // Used to avoid multiple changes.
    uint8_t             m_oldState;
    uint8_t             m_oldEffect;

    struct EnvironmentHandler {
        EnvironmentHandler() : address(nullptr), r12(nullptr), buffer(nullptr) { }

        uint32_t* address;
        uint32_t* r12;
        uint32_t* buffer;
    };
    EnvironmentHandler  m_previous;
};

#endif
