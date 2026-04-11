#ifndef CORE_COLTRANS_H
#define CORE_COLTRANS_H

#include "RLib/ColourTrans.h"
#include "Intercept.h"

class CoreWS;
class JobWS;

class InterceptColTrans : public InterceptorBase {
public:
    static VectorReturn intercept(OS::Regs& regs, CoreWS& ws);

    // Deal with calling the PaletteV and then read palette.
    // Errors not correctly handled in ARM code - this gracefully ignores them.
    static uint32_t readPalette(uint32_t pixval, uint32_t type);

private:
    InterceptColTrans(CoreWS& ws, JobWS& job, FileHandle handle)
        : m_ws(ws), m_job(job), m_handle(handle)
    { }

    VectorReturn selectTable(OS::Regs& regs);
    VectorReturn setGCOL(OS::Regs& regs);
    VectorReturn retCN(OS::Regs& regs);
    VectorReturn retModeCN(OS::Regs& regs);
    VectorReturn setOppGCOL(OS::Regs& regs);
    VectorReturn retOppCN(OS::Regs& regs);
    VectorReturn retModeOppCN(OS::Regs& regs);
    VectorReturn setFontCols(OS::Regs& regs);
    VectorReturn generateTable(OS::Regs& regs);

    VectorReturn tableGenerate(OS::Regs& regs);
    VectorReturn pass(OS::Regs& regs) { return pass(); }
    VectorReturn pass();

private:
    CoreWS&     m_ws;
    JobWS&      m_job;
    FileHandle  m_handle;

    typedef VectorReturn (InterceptColTrans::*Handler)(OS::Regs&);

    static const Handler s_table[];
};

#endif
