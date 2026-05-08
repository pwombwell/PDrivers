#ifndef CORE_MISCOP_H
#define CORE_MISCOP_H

#include "Workspace.h"

#include "RLib/RLib.h"

namespace MiscOp {
enum PDriverMiscOp {
    PDriverMiscOp_AddFont       = 0,
    PDriverMiscOp_RemoveFonts   = 1,
    PDriverMiscOp_ListFonts     = 2
};

MyError addFont(const OS::Regs& regs, CoreWS& ws);
MyError removeFonts(CoreWS& ws);
MyError enumFonts(OS::Regs& regs, CoreWS& ws);


} // namespace MiscOp

#endif
