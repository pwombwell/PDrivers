#include "MiscOp.h"

#include "Job.h"
#include "Workspace.h"

#include "FontNameMap.h"

// Font MiscOps act on the job's copy while a job is selected.
static FontNameMap& fontList(CoreWS& ws)
{
    if (ws.currentJob() != nullptr)
        return ws.currentJob()->jobfontlist;

    return ws.fontlist;
}

namespace MiscOp {

MyError addFont(const OS::Regs& regs)
{
    Utils::CtrlStringView riscosName(regs.as<const char*>(1));
    Utils::CtrlStringView alienName(regs.as<const char*>(2));
    FontNameEntry::Word word = regs.as<FontNameEntry::Word>(3);
    FontNameEntry::AddFlag flags = regs.as<FontNameEntry::AddFlag>(4);

    return addFont(riscosName, alienName, word, flags);
}

MyError addFont(const Utils::CtrlStringView& riscosName,
                const Utils::CtrlStringView& alienName,
                FontNameEntry::Word word,
                FontNameEntry::AddFlag addFlags)
{
    return fontList(CoreWS::instance()).addFont(riscosName, alienName, word, addFlags);
}

MyError removeFonts(CoreWS& ws)
{
    fontList(ws).removeFonts();
    return nullptr;
}

MyError enumFonts(OS::Regs& regs, CoreWS& ws)
{
    FontNameMapEnumerationRecord* buffer = regs.as<FontNameMapEnumerationRecord*>(1);
    uint32_t& size = regs[2];
    uint32_t& handle = regs[3]; // enumeration handle (aliases into regs)

    fontList(ws).enumerate(buffer, size, handle);

    // Update buffer (size and handle are updated, too).
    regs.set<FontNameMapEnumerationRecord>(1, buffer);

    return nullptr;
}

} // namespace MiscOp
