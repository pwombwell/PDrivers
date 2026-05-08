#ifndef CORE_MISCOP_H
#define CORE_MISCOP_H

#include "PDriver.h"
#include "FontNameMap.h"

#include "RLib/RLib.h"

class CtrlString;

namespace MiscOp {
enum PDriverMiscOp {
    PDriverMiscOp_AddFont       = 0,
    PDriverMiscOp_RemoveFonts   = 1,
    PDriverMiscOp_ListFonts     = 2
};

MyError addFont(const OS::Regs& regs);
MyError removeFonts(CoreWS& ws);
MyError enumFonts(OS::Regs& regs, CoreWS& ws);

MyError addFont(const CtrlString& riscosName,
                const CtrlString& alienName,
                FontNameEntry::Word word,
                FontNameEntry::AddFlag addFlags);

} // namespace MiscOp

#endif
