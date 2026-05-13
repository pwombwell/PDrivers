#include "PDriver.h"
#include "FontNameMap.h"

#include "MsgCode.h"
#include "Workspace.h"

#include <stdlib.h>
#include <string.h>

FontNameEntry::FontNameEntry(size_t size, FontNameEntry::Word word)
    : m_size(size)
    , m_word(word)
    , m_alienName(nullptr)
    , m_next(nullptr)
{ }

void* FontNameEntry::operator new(size_t, size_t totalSize)
{
    return malloc(totalSize);
}

void FontNameEntry::operator delete(void* p)
{
    free(p);
}

FontNameEntry* FontNameEntry::create(const Utils::CtrlStringView& riscos,
                                     const Utils::CtrlStringView& alien,
                                     FontNameEntry::Word word)
{
    size_t riscosLen = riscos.size();
    size_t alienLen = alien.size();
    size_t total = sizeof(FontNameEntry) + riscosLen + alienLen;
    total = (total + 3) & ~size_t(3);

    FontNameEntry* block = new (total) FontNameEntry(total, word);
    if (!block)
        return nullptr;

    char* riscosDst = (char*)(block+1);
    if (riscosLen != 0)
        riscos.copyAsNul(riscosDst);

    if (alienLen == 0) {
        block->m_alienName = nullptr;
    } else {
        char* alienDst = riscosDst + riscosLen;
        block->m_alienName = alienDst;
        alien.copyAsNul(alienDst);
    }

    return block;
}

// `selectjob_copyfontsloop`
FontNameEntry* FontNameEntry::clone() const
{
    // FontBlock has two strings appended past it.
    FontNameEntry* block = new (m_size) FontNameEntry(m_size, m_word);
    if (!block)
        return nullptr;

    size_t dataLen = m_size - sizeof(FontNameEntry);
    memcpy(block + 1, this + 1, dataLen);

    if (m_alienName == nullptr) {
        block->m_alienName = nullptr;
    } else {
        ptrdiff_t alienOffset = m_alienName - (const char*)this;
        block->m_alienName = ((char*)block) + alienOffset;
    }

    return block;
}

bool FontNameEntry::matchesRiscosName(const Utils::CtrlStringView& riscosName) const
{
    return Utils::CtrlStringView(riscos()).equalsIgnoreCase(riscosName);
}

static char lowerAscii(char ch)
{
    if (ch >= 'A' && ch <= 'Z')
        return char(ch + ('a' - 'A'));

    return ch;
}

static const char* fontNameField(const char* s)
{
    if (s == nullptr)
        return "";

    if (s[0] == '\\' && s[1] == 'F')
        return s + 2;

    return s;
}

static bool fontIdentifierIsBareName(const char* s)
{
    if (s == nullptr)
        return true;

    while ((uint8_t)*s >= 32) {
        if (*s == '\\')
            return false;
        ++s;
    }

    return true;
}

// FIXME: Should update to use FontIdentifier
static bool fontNameFieldEquals(const char* lhs, const char* rhs)
{
    lhs = fontNameField(lhs);
    rhs = fontNameField(rhs);

    for (;;) {
        char lhsCh = *lhs;
        char rhsCh = *rhs;

        if ((uint8_t)lhsCh < 32)
            lhsCh = 0;
        if ((uint8_t)rhsCh < 32)
            rhsCh = 0;

        if (lhsCh == '\\' && lhs[1] == 'E')
            lhsCh = 0;
        if (rhsCh == '\\' && rhs[1] == 'E')
            rhsCh = 0;

        lhsCh = lowerAscii(lhsCh);
        rhsCh = lowerAscii(rhsCh);

        if (lhsCh != rhsCh)
            return false;

        if (lhsCh == 0)
            return true;

        ++lhs;
        ++rhs;
    }
}

// FontNameEntry ----------------------------------------------------------------
FontNameMap::~FontNameMap()
{
    removeFonts();
}

FontNameEntry* FontNameMap::findByRiscosName(const Utils::CtrlStringView& riscosName) const
{
    FontNameEntry* block = head();
    while (block != nullptr) {
        if (block->matchesRiscosName(riscosName))
            return block;

        block = block->next();
    }

    return nullptr;
}

// `font_locatename`
const char* FontNameMap::locateName(Font::Identifier identifier,
                                    FontNameEntry::Word resourceWord) const
{
    Utils::CtrlStringView identifierString(identifier.text());

    for (const FontNameEntry* block = head(); block != nullptr; block = block->next()) {
        if (block->word() != resourceWord)
            continue;

        const char* local = block->riscos();
        int cmp = Font::Identifier(local).compareByNameEncodingMatrix(identifier);
        Utils::CtrlStringView localString(local);

        if (cmp != 0) {
            if (!fontIdentifierIsBareName(identifier.text()))
                continue;

            if (!fontNameFieldEquals(local, identifier.text()))
                continue;
        }

        return block->alien();
    }

    return nullptr;
}

// FIXME: For PDF while we don't handle encodings.
const char* FontNameMap::locateNameNoEncoding(Font::Identifier identifier,
                                              FontNameEntry::Word resourceWord) const
{
    Utils::CtrlStringView identifierString(identifier.text());

    for (const FontNameEntry* block = head(); block != nullptr; block = block->next()) {
        if (block->word() != resourceWord)
            continue;

        const char* local = block->riscos();
        if (fontNameFieldEquals(local, identifier.text()))
            return block->alien();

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
    FontNameEntry* existing = findByRiscosName(riscosName);

    if (existing != nullptr) {
        if (!!(addFlags & FontNameEntry::AddFlag_OverwriteExisting)) {
            // Remove existing entry from from list, and free it.
            remove(existing);
            delete existing;

            // Attempt to add again and hope that it.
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

void FontNameMap::removeFonts()
{
    FontNameEntry* block;

    while ((block = detachHead()) != nullptr) {
        delete block;
    }
}

// `miscop_enumfonts` (but caller is responsible for determining which list.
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

    while (block != nullptr) {
        if (size < sizeof(FontNameMapEnumerationRecord))
            return;

        buffer->riscosName = block->riscos();
        buffer->alienName = block->alien();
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
MyError FontNameMap::duplicate(FontNameMap& other)
{
    for (const FontNameEntry* block = other.head();
         block != nullptr;
         block = block->next())
    {
        FontNameEntry* clone = block->clone();
        if (clone == nullptr)
            return MyError::OOM();

        addHead(clone);
    }

    return nullptr;
}
