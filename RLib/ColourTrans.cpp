#include "ColourTrans.h"

#include "swis.h"

Error* ColourTrans::xgenerateTableGetSize(const _kernel_swi_regs& regs, uint32_t& size)
{
    return _swix(ColourTrans_GenerateTable, _INR(0,7) | _OUT(4),
                 regs.r[0], regs.r[1], regs.r[2], regs.r[3], 0,
                 regs.r[5], regs.r[6], regs.r[7], &size);
}

Error* ColourTrans::xgenerateTable(const _kernel_swi_regs& regs)
{
    return _swix(ColourTrans_GenerateTable, _INR(0,7),
                 regs.r[0], regs.r[1], regs.r[2], regs.r[3], regs.r[4],
                 regs.r[5], regs.r[6], regs.r[7]);
}

Error* ColourTrans::xreturnGCOLForMode(uint32_t paletteEntry,
                                       uint32_t mode,
                                       uint32_t* palette,
                                       uint32_t& gcol)
{
    return _swix(ColourTrans_ReturnGCOLForMode, _INR(0,3) | _OUT(0),
                 paletteEntry, mode, palette, &gcol);
}

Error* ColourTrans::xinvalidateCache(void)
{
    return _swix(ColourTrans_InvalidateCache, 0);
}
