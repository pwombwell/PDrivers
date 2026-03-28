#include "ColourTrans.h"

#include "swis.h"

namespace ColourTrans {

MyError ColourTrans::xgenerateTableGetSize(OS::Mode sourceMode, 
                                          const OS::PaletteBase* sourcePalette,
                                          OS::Mode destMode,
                                          const OS::PaletteBase* destPalette,
                                          TableFlags flags,
                                          uint32_t& size)
{
    return _swix(ColourTrans_GenerateTable, _INR(0,7) | _OUT(4),
                 sourceMode, sourcePalette, destMode, destPalette, flags,
                 &size);
}

MyError ColourTrans::xreturnGCOLForMode(uint32_t paletteEntry,
                                       uint32_t mode,
                                       uint32_t* palette,
                                       uint32_t& gcol)
{
    return _swix(ColourTrans_ReturnGCOLForMode, _INR(0,3) | _OUT(0),
                 paletteEntry, mode, palette, &gcol);
}

} // namespace
