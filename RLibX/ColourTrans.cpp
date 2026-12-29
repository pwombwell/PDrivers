#include "kernel.h"

#include "ColourTrans.h"

#include "swis.h"

namespace riscos {
namespace ColourTrans {

MyError generateTable(OS::Mode sourceMode,
                      const OS::PaletteBase* sourcePalette,
                      OS::Mode destMode,
                      const OS::PaletteBase* destPalette,
                      ColourTrans::Table* transTab,
                      TableFlags flags,
                      void* transferWorkspace,
                      void* transferFunction)
{
    return _swix(ColourTrans_GenerateTable, _INR(0,7),
                 sourceMode.toNumber(), sourcePalette, destMode.toNumber(), destPalette, transTab,
                 flags, transferWorkspace, transferFunction);
}

MyError generateTableGetSize(OS::Mode sourceMode,
                             const OS::PaletteBase* sourcePalette,
                             OS::Mode destMode,
                             const OS::PaletteBase* destPalette,
                             TableFlags flags,
                             void* transferWorkspace,
                             void* transferFunction,
                             uint32_t& size)
{
    return _swix(ColourTrans_GenerateTable, _INR(0,7) | _OUT(4),
                 sourceMode.toNumber(), sourcePalette, destMode.toNumber(), destPalette, 0, flags,
                 transferWorkspace, transferFunction, &size);
}

MyError returnGCOLForMode(uint32_t paletteEntry,
                          uint32_t mode,
                          uint32_t* palette,
                          uint32_t& gcol)
{
    return _swix(ColourTrans_ReturnGCOLForMode, _INR(0,2) | _OUT(0),
                 paletteEntry, mode, palette, &gcol);
}

MyError invalidateCache()
{
    return _swix(ColourTrans_InvalidateCache, 0);
}

} } // namespace riscos::ColourTrans
