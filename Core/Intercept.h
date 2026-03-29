#ifndef INTERCEPT_H
#define INTERCEPT_H

#include "RLib/RLib.h"
#include "RLibX/Utils/EnumBitmaskOps.h"

// Values for the 'intercepting' and 'shouldintercept' flags.
enum Intercept { // FIXME: Rename InterceptFlag(s)?
    Intercept_None      = 0,
    Intercept_Wrch      = 1u<<0,
    Intercept_ColTrans  = 1u<<1,
    Intercept_Draw      = 1u<<2,
    Intercept_Sprite    = 1u<<3,
    Intercept_Byte      = 1u<<4,
    Intercept_Font      = 1u<<5,
    Intercept_JPEG      = 1u<<6,
    Intercept_All       = (1u<<7)-1
};
DEFINE_ENUM_BITWISE_OPERATORS(Intercept);

/* Values for the 'passthrough' flags. */
enum Passthrough /* : uint8_t */ {
    Passthrough_None        = 0,
    Passthrough_Wrch        = Intercept_Wrch,
    Passthrough_ColTrans    = Intercept_ColTrans,
    Passthrough_Draw        = Intercept_Draw,
    Passthrough_Sprite      = Intercept_Sprite,
    Passthrough_Byte        = Intercept_Byte
};
DEFINE_ENUM_BITWISE_OPERATORS(Passthrough);

class CoreWS;

class InterceptorBase {
public:
    class Regs {
    public:
#ifdef RO_KERNEL_INCLUDED
        Regs(_kernel_swi_regs* regs) { m_regs = (uint32_t*)regs; }

        _kernel_swi_regs* toKernel() { return (_kernel_swi_regs*)m_regs; }
#endif

    uint32_t& operator[](size_t i) { return m_regs[i]; }
    const uint32_t& operator[](size_t i) const { return m_regs[i]; }

    private:
        uint32_t* m_regs;
    };
};

// Maybe rename InterceptManager?
class Interceptor {
public:
    void bind(CoreWS& ws) { m_ws = &ws; }

    // Routine to initialise the interception data to its standard state just
    // after the printer driver is initialised or after a soft reset. Assumptions
    // made:
    //   (a) Output is directed to the screen at the time.
    //   (b) We are not in a Wimp error report.
    //   (c) No interceptions are currently in effect.
    // All three of these assumptions are necessarily true on a soft reset, and
    // (c) is necessarily true on initialisation. It is a mistake to initialise
    // the PDriver module when (a) or (b) is not true.
    //   NB does not return errors. V insignificant on exit.
    void init();

    // Routine to adjust the interceptions being made at a time that the
    // 'shouldintercept' byte has not changed, but other circumstances (e.g.
    // existence of an active print job, output to sprite status, Wimp error
    // reporting) have.
    //   If an error occurs during OS_Claim or OS_Release, an attempt will be made
    // to clear all interceptions. The error will be reported only if V was clear
    // on entry (i.e. there was no error). Under all other circumstances, the
    // routine preserves all registers and flags.
    MyError adjust(MyError errIn);

    // Routine to change the current interceptions to fit the circumstances. The
    // rules are:
    //   (a) If a Wimp error is currently being reported, turn off all
    //       interceptions.
    //   (b) If there is no active print job, turn off all interceptions.
    //   (c) If there is an active print job and output is neither directed to
    //       the screen nor to that job's sprite, turn off all interceptions.
    //   (d) Otherwise set up the interceptions indicated by 'shouldintercept'.
    //
    // R3 contains the interceptions wanted on entry.
    //   If an error occurs during OS_Claim or OS_Release, an attempt will be made
    // to clear all interceptions. The error will be reported only if V was clear
    // on entry (i.e. there was no error). Under all other circumstances, the
    // routine preserves all registers and flags.
    MyError change(MyError errIn, Intercept wanted);

    Passthrough getPassthrough() const { return m_passthrough; }
    void setPassthrough(Passthrough v) { m_passthrough = v; }
    void addPassthrough(Passthrough v) { m_passthrough |= v; }
    bool hasPassthrough(Passthrough v) const { return !!(m_passthrough & v); }

    void setWimpReportError(bool open) { m_wimpReportFlag = open; }
    bool hasWimpReportError() const { return m_wimpReportFlag; }

private:
    MyError change(MyError errIn, Intercept wanted, bool recursed);

private:
    CoreWS& ws() const { return *m_ws; }

private:
    // Which vectors (and font calls) we are currently intercepting.
    Intercept   m_intercepting;

    // Which vectors (and font calls) we want to be intercepting at present.
    Intercept   m_shouldIntercept;

    // Whether we are passing various types of call through to their normal handlers.
    Passthrough m_passthrough;

    // Whether this print job is suspended because of the Wimp reporting an error.
    bool        m_wimpReportFlag;

    CoreWS*     m_ws;
};

class AutoPassthrough {
public:
    AutoPassthrough(Interceptor& interceptor, Passthrough type) : m_interceptor(interceptor)
{
        m_start = interceptor.getPassthrough();
        interceptor.addPassthrough(type);
    }
    ~AutoPassthrough() { m_interceptor.setPassthrough(m_start); }

private:
    Interceptor&    m_interceptor;
    Passthrough     m_start;
};

// Based on cmhg's return values - error pointer or bool.
class VectorReturn {
public:
    VectorReturn(const MyError& error) { m_ret = uint32_t(uintptr_t(error.raw())); }

    static VectorReturn claim() { VectorReturn v; v.m_ret = 0; return v; }
    static VectorReturn pass() { VectorReturn v; v.m_ret = 1; return v; }

    bool isClaim() const { return m_ret == 0; }
    bool isError() const { return m_ret > 1; }

    int toCMHG() const { return (int)m_ret; }
    MyError toError() const { return MyError((const OS::ErrorBlock<1>&)m_ret); }

private:
    VectorReturn();

    uint32_t m_ret;
};

MyError claimMonitorOutput(CoreWS& ws);
MyError releaseMonitorOutput(CoreWS& ws);
void initintercept(CoreWS& ws);
MyError adjustintercept(CoreWS& ws);
MyError changeintercept(CoreWS& ws, Intercept wanted);

#endif
