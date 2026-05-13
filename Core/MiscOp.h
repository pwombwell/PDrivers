#ifndef CORE_MISCOP_H
#define CORE_MISCOP_H

#include "PDriver.h"
#include "FontNameMap.h"

#include "RLib/RLib.h"

namespace riscos { namespace Utils {
class CtrlStringView;
}}

namespace MiscOp {
enum PDriverMiscOp {
    PDriverMiscOp_AddFont       = 0,
    PDriverMiscOp_RemoveFonts   = 1,
    PDriverMiscOp_ListFonts     = 2
};

MyError addFont(const OS::Regs& regs);
MyError removeFonts(CoreWS& ws);
MyError enumFonts(OS::Regs& regs, CoreWS& ws);

MyError addFont(const Utils::CtrlStringView& riscosName,
                const Utils::CtrlStringView& alienName,
                FontNameEntry::Word word,
                FontNameEntry::AddFlag addFlags);

} // namespace MiscOp

#endif
