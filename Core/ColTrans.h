#ifndef CORE_COLTRANS_H
#define CORE_COLTRANS_H

#include "RLib/ColourTrans.h"
#include "Intercept.h"

class CoreWS;
class JobWS;

class InterceptColTrans : public InterceptorBase {
public:
    static VectorReturn intercept(Regs& regs, CoreWS& ws);

private:
    InterceptColTrans(CoreWS& ws, JobWS& job, FileHandle handle)
        : m_ws(ws), m_job(job), m_handle(handle)
    { }

    VectorReturn selectTable(Regs& regs);
    VectorReturn setGCOL(Regs& regs);
    VectorReturn retCN(Regs& regs);
    VectorReturn retModeCN(Regs& regs);
    VectorReturn setOppGCOL(Regs& regs);
    VectorReturn retOppCN(Regs& regs);
    VectorReturn retModeOppCN(Regs& regs);
    VectorReturn setFontCols(Regs& regs);
    VectorReturn generateTable(Regs& regs);

    VectorReturn tableGenerate(Regs& regs);
    VectorReturn pass();

private:
    CoreWS&     m_ws;
    JobWS&      m_job;
    FileHandle  m_handle;
};

/* Deal with calling the PaletteV and then read palette. */
uint32_t intcolour_readpalette(uint32_t pixval, uint32_t entries);


#endif
