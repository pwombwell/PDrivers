#include "Workspace.h"
#include <string.h>

PDriverWS& CoreWS::toPDriverWS()
{
    return *(PDriverWS*)this;
}

const PDriverWS& CoreWS::toPDriverWS() const
{
    return *(const PDriverWS*)this;
}

_kernel_oserror* allocatePDriverWS(CoreWS*& wsOut)
{
    void* block = nullptr;
    _kernel_oserror* err = rma_claim(sizeof(PDriverWS), block);
    if (err != nullptr)
        return err;

    memset(block, 0, sizeof(PDriverWS));
    PDriverWS* ws = (PDriverWS*)block;
    ws->fontPaint() = FontPaintState();
    wsOut = ws;
    return nullptr;
}

void freePDriverWS(CoreWS* ws)
{
    if (ws == nullptr)
        return;

    (void)rma_free(ws);
}
