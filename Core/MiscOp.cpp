#include "MiscOp.h"

#include "FontMap.h"

static FontMap& fontList(CoreWS& ws)
{
    if (ws.currentJob() != nullptr)
        return ws.currentJob()->jobfontlist;

    return ws.fontlist;
}

MyError addFont(const OS::Regs& regs, CoreWS& ws)
{
    CtrlString riscosName(regs.as<const char*>(1));
    CtrlString alienName(regs.as<const char*>(2));
    FontMapEntry::Word word = regs.as<FontMapEntry::Word>(3);
    FontMapEntry::AddFlag addFlags = regs.as<FontMapEntry::AddFlag>(4);

    return fontList(ws).addFont(riscosName, alienName, word, addFlags);
}

MyError removeFonts(CoreWS& ws)
{
    fontList(ws).removeFonts();
    return nullptr;
}

MyError enumFonts(OS::Regs& regs, CoreWS& ws)
{
    FontMapEnumerationRecord* buffer = regs.as<FontMapEnumerationRecord*>(1);
    uint32_t& size = regs[2];
    uint32_t& handle = regs[3]; // enumeration handle (aliases into regs)

    fontList(ws).enumerate(buffer, size, handle);

    // Update buffer (size and handle are updated, too).
    regs.set<FontMapEnumerationRecord>(1, buffer);

    return nullptr;
}

