#include "PDriver.h"
#include "FontNameMap.h"

#include "MsgCode.h"
#include "Workspace.h"

#include <stdlib.h>
#include <string.h>

FontNameEntry* FontNameEntry::create(const Utils::CtrlStringView& riscosName,
                                     const Utils::CtrlStringView& alienName,
                                     FontNameEntry::Word word)
{
    String riscos, alien;

    if (!riscos.init(riscosName) || !alien.init(alienName))
        return nullptr;

    return new FontNameEntry(riscos, alien, word);
}

bool FontNameEntry::matches(const Utils::CtrlStringView& riscosName) const
{
    return riscosName.equalsIgnoreCase(m_riscos);
}

static bool fontIdentifierIsBareName(const Utils::StringView& s)
{
    if (s.isNull())
        return true;

    for (size_t pos = 0; pos < s.length(); ++pos) {
        char c = s.data()[pos];
        if (uint8_t(c) < 32)
            return true;
        if (c == '\\')
            return false;
    }

    return true;
}

static bool fontNameFieldEquals(const Font::Identifier& lhs,
                                const Font::Identifier& rhs)
{
    return Font::Identifier::compareSegmentCaseless(lhs.locateName(),
                                                    rhs.locateName()) == 0;
}

// FontNameEntry ----------------------------------------------------------------
FontNameMap::~FontNameMap()
{
    removeFonts();
}

FontNameEntry* FontNameMap::find(const Utils::CtrlStringView& riscosName) const
{
    FontNameEntry* block = head();
    while (block != nullptr) {
        if (block->matches(riscosName))
            return block;

        block = block->next();
    }

    return nullptr;
}

// `font_locatename`
const String* FontNameMap::locateName(const Font::Identifier& identifier,
                                      FontNameEntry::Word resourceWord) const
{
    for (const FontNameEntry* block = head(); block != nullptr; block = block->next()) {
        if (block->word() != resourceWord)
            continue;

        const String& local = block->riscos();
        int cmp = Font::Identifier(local).compareByNameEncodingMatrix(identifier);

        if (cmp != 0) {
            if (!fontIdentifierIsBareName(identifier.text()))
                continue;

            if (!fontNameFieldEquals(Font::Identifier(local), identifier))
                continue;
        }

        return &block->alien();
    }

    return nullptr;
}

// FIXME: For PDF while we don't handle encodings.
const String* FontNameMap::locateNameNoEncoding(const Font::Identifier& identifier,
                                                FontNameEntry::Word resourceWord) const
{
    for (const FontNameEntry* block = head(); block != nullptr; block = block->next()) {
        if (block->word() != resourceWord)
            continue;

        if (fontNameFieldEquals(Font::Identifier(block->riscos()), identifier))
            return &block->alien();

//        debugLog("FontNameEntry %s %s %u  id:%.*s cmp:%d", block->riscos(), block->alien(), block->word(),
//                 identifierString.length(), identifierString.text(), cmp);
    }

    return nullptr;
}

MyError FontNameMap::addFont(const Utils::CtrlStringView& riscosName,
                             const Utils::CtrlStringView& alienName,
                             FontNameEntry::Word word,
                             FontNameEntry::AddFlag addFlags)
{
    FontNameEntry* existing = find(riscosName);

    if (existing != nullptr) {
        if (!!(addFlags & FontNameEntry::AddFlag_OverwriteExisting)) {
            // Remove existing entry from from list, and free it.
            remove(existing);
            delete existing;

            // Attempt to add again.
            return addFont(riscosName, alienName, word, addFlags);
        }

        MsgCode& msgs(CoreWS::instance().messages);
        return msgs.lookupError(ErrorBlock_PrintNoDuplicates);
    }

    FontNameEntry* newBlock = FontNameEntry::create(riscosName, alienName, word);
    if (newBlock == nullptr)
        return MyError::OOM();

    addTail(newBlock);

    return nullptr;
}

MyError FontNameMap::addFont(const Utils::String& riscosName,
                             const Utils::String& alienName,
                             FontNameEntry::Word word,
                             FontNameEntry::AddFlag addFlags)
{
    FontNameEntry* existing = find(Utils::CtrlStringView(riscosName.c_str(),
                                                         riscosName.length()));

    if (existing != nullptr) {
        if (!!(addFlags & FontNameEntry::AddFlag_OverwriteExisting)) {
            // Remove existing entry from from list, and free it.
            remove(existing);
            delete existing;

            // Attempt to add again.
            return addFont(riscosName, alienName, word, addFlags);
        }

        MsgCode& msgs(CoreWS::instance().messages);
        return msgs.lookupError(ErrorBlock_PrintNoDuplicates);
    }

    FontNameEntry* newBlock = new FontNameEntry(riscosName, alienName, word);
    if (newBlock == nullptr)
        return MyError::OOM();

    addTail(newBlock);

    return nullptr;
}

void FontNameMap::removeFonts()
{
    FontNameEntry* block;

    while ((block = detachHead()) != nullptr) {
        delete block;
    }
}

// `miscop_enumfonts`
// A null buffer measures the space required. Otherwise the handle tells the
// caller where to resume, with zero returned at the end of the list.
void FontNameMap::enumerate(FontNameMapEnumerationRecord*& buffer,
                            uint32_t& size, uint32_t& handle) const
{
//    FontNameEntry* block = List::head(); <- Norcroft doesn't like the shorthand.

    FontNameEntry* block = Utils::List<FontNameEntry>::head();
    uint32_t skip = handle;

    // `miscop_enumfontsskip`
    while (skip != 0 && block != nullptr) {
        block = block->next();
        skip--;
    }

    // The assembler returns immediately if asked to skip past the end,
    // leaving handle unchanged.
    if (skip != 0)
        return;

    if (buffer == nullptr) {
        while (block != nullptr) {
            size += sizeof(FontNameMapEnumerationRecord);
            handle++;
            block = block->next();
        }

        if (block == nullptr)
            handle = 0;

        return;
    }

    // The returned name pointers refer to entries in this list.
    while (block != nullptr) {
        if (size < sizeof(FontNameMapEnumerationRecord))
            return;

        buffer->riscosName = block->riscos().c_str();
        buffer->alienName = block->alien().c_str();
        buffer->word = block->word();

        buffer++;
        size -= sizeof(FontNameMapEnumerationRecord);
        handle++;
        block = block->next();
    }

    handle = 0;
}

FontNameEntry*
FontNameMap::head() const
{
    // Norcroft doesn't like the shorthand (see enumerate)
    return Utils::List<FontNameEntry>::head();
}

// `selectjob_copyfontlist`
// Copy the current global font list and allocate it to the current job,
// this is required so that the global list can be removed and not disturb
// the local one to this job.  Copying the blocks results in them being linked
// in the wrong order.
bool FontNameMap::duplicate(FontNameMap& other)
{
    for (const FontNameEntry* block = other.head();
         block != nullptr;
         block = block->next())
    {
        FontNameEntry* clone = new FontNameEntry(*block);
        if (clone == nullptr)
            return false;

        addHead(clone);
    }

    return true;
}
