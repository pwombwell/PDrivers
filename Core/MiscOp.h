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
    PDriverMiscOp_ListFonts     = 2,
    PDriverMiscOp_AddBookmark   = 3,
    PDriverMiscOp_AddLink       = 4,
    PDriverMiscOp_AddLinkTarget = 5
};

// The flags word encodes one mode in bits 0–1. All other bits are zero.
enum BookmarkMode {
    Bookmark_Page        = 0,
    Bookmark_Box         = 1,
    Bookmark_DeclareOnly = 2
};

enum LinkMode {
    Link_Internal = 0,
    Link_URL      = 1
};

enum LinkTargetMode {
    LinkTarget_Box  = 0,
    LinkTarget_Page = 1
};

MyError printMetadata(const OS::Regs& regs, CoreWS& ws);
MyError addFont(const OS::Regs& regs);
MyError removeFonts(CoreWS& ws);
MyError enumFonts(OS::Regs& regs, CoreWS& ws);

MyError addFont(const Utils::CtrlStringView& riscosName,
                const Utils::CtrlStringView& alienName,
                FontNameEntry::Word word,
                FontNameEntry::AddFlag addFlags);

} // namespace MiscOp

#endif
