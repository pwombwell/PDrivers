#pragma once
#ifndef RLIB_OS_H
#define RLIB_OS_H

#include "OS/Colour.h"
#include "OS/Constants.h"
#include "OS/Error.h"
#include "OS/Mode.h"
#include "OS/Sprite.h"

namespace riscos { namespace OS {

class Regs {
    public:
#ifdef RO_KERNEL_INCLUDED
        // If kernel.h has been included, casts to/from _kernel_swi_regs.
        Regs(_kernel_swi_regs* regs) { m_regs = (uint32_t*)regs; }

        _kernel_swi_regs* toKernel() { return (_kernel_swi_regs*)m_regs; }
#endif

    uint32_t& operator[](size_t i) { return m_regs[i]; }
    const uint32_t& operator[](size_t i) const { return m_regs[i]; }

    private:
        uint32_t* m_regs;
};

} } // namespace OS

#endif
