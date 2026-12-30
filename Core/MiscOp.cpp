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

MyError printMetadata(const OS::Regs& regs, CoreWS& ws)
{
    CoreJobWS* job = ws.currentJob();
    if (job == nullptr)
        return ws.messages.lookupError(ErrorBlock_PrintNoJobSelected);

    const uint32_t id = regs[1];
    const uint32_t rectangleId = regs[2];
    const uint32_t flags = regs[3];
    const Rect<OS::Unit>* box = regs.as<const Rect<OS::Unit>*>(4);
    switch (regs[0]) {
    case PDriverMiscOp_AddBookmark:
        return job->addBookmark(id, rectangleId, flags, box, regs.as<const char*>(5),
                                regs[6], regs[7]);
    case PDriverMiscOp_AddLink:
        return job->addLink(id, rectangleId, flags, box, regs.as<const char*>(5));
    case PDriverMiscOp_AddLinkTarget:
        return job->addLinkTarget(id, rectangleId, flags, box);
    default:
        return ws.messages.lookupError(ErrorBlock_PrintBadMiscOp);
    }
}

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
