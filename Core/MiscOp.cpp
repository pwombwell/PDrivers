#include "MiscOp.h"

#include "FontNameMap.h"

static FontNameMap& fontList(CoreWS& ws)
{
    if (ws.currentJob() != nullptr)
        return ws.currentJob()->jobfontlist;

    return ws.fontlist;
}

MyError addFont(const OS::Regs& regs, CoreWS& ws)
{
    CtrlString riscosName(regs.as<const char*>(1));
    CtrlString alienName(regs.as<const char*>(2));
    FontNameEntry::Word word = regs.as<FontNameEntry::Word>(3);
    FontNameEntry::AddFlag addFlags = regs.as<FontNameEntry::AddFlag>(4);

    return fontList(ws).addFont(riscosName, alienName, word, addFlags);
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

