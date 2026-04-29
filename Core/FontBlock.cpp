#include "PDriver.h"
#include "FontBlock.h"

#include "MsgCode.h"
#include "Workspace.h"

#include <stdlib.h>
#include <string.h>

FontBlock::FontBlock(size_t size, FontBlockWord word)
    : m_size(size)
    , m_word(word)
    , m_alienName(nullptr)
    , m_next(nullptr)
{ }

void* FontBlock::operator new(size_t, size_t totalSize)
{
    return malloc(totalSize);
}

void FontBlock::operator delete(void* p)
{
    free(p);
}

FontBlock* FontBlock::create(const CtrlString& riscos,
                             const CtrlString& alien,
                             FontBlockWord word)
{
    size_t riscosLen = riscos.size();
    size_t alienLen = alien.size();
    size_t total = sizeof(FontBlock) + riscosLen + alienLen;
    total = (total + 3) & ~size_t(3);

    FontBlock* block = new (total) FontBlock(total, word);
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
FontBlock* FontBlock::clone() const
{
    // FontBlock has two strings appended past it.
    FontBlock* block = new (m_size) FontBlock(m_size, m_word);
    if (!block)
        return nullptr;

    size_t dataLen = m_size - sizeof(FontBlock);
    memcpy(block + 1, this + 1, dataLen);

    if (m_alienName == nullptr) {
        block->m_alienName = nullptr;
    } else {
        ptrdiff_t alienOffset = m_alienName - (const char*)this;
        block->m_alienName = ((char*)block) + alienOffset;
    }

    return block;
}

bool FontBlock::matchesRiscosName(const CtrlString& riscosName) const
{
    return CtrlString(riscos()).equalsIgnoreCase(riscosName);
}

// FontBlockList ---------------------------------------------------------------
FontBlockList::~FontBlockList()
{
    removeFonts();
}

FontBlock* FontBlockList::findByRiscosName(const CtrlString& riscosName) const
{
    FontBlock* block = head();
    while (block != nullptr) {
        if (block->matchesRiscosName(riscosName))
            return block;

        block = block->next();
    }

    return nullptr;
}

const char* FontBlockList::findAlienNameForIdentifier(Font::Identifier identifier,
                                                      FontBlockWord resourceWord) const
{
    for (const FontBlock* block = head(); block != nullptr; block = block->next()) {
        if (block->word() != resourceWord)
            continue;

        const char* local = block->riscos();
        if (Font::Identifier(local).compareByNameEncodingMatrix(identifier) != 0)
            continue;

        return block->alien();
    }

    return nullptr;
}

MyError FontBlockList::addFont(const CtrlString& riscosName,
                               const CtrlString& alienName,
                               FontBlockWord word,
                               FontBlockAddFlag addFlags)
{
    FontBlock* existing = findByRiscosName(riscosName);

    if (existing != nullptr) {
        if (!!(addFlags & FontBlockAddFlag_OverwriteExisting)) {
            // Remove existing entry from from list, and free it.
            remove(existing);
            delete existing;

            // Attempt to add again and hope that it.
            return addFont(riscosName, alienName, word, addFlags);
        }

        MsgCode& msgs(CoreWS::instance().messages);
        return msgs.lookupError(ErrorBlock_PrintNoDuplicates);
    }

    FontBlock* newBlock = FontBlock::create(riscosName, alienName, word);
    if (newBlock == nullptr)
        return MyError::OOM();

    addHead(newBlock);

    return nullptr;
}

void FontBlockList::removeFonts()
{
    FontBlock* block;

    while ((block = detachHead()) != nullptr) {
        debugLog("remotefonts %p", block);
        delete block;
    }
}

// `miscop_enumfonts` (but caller is responsible for determining which list.
void FontBlockList::enumerate(FontBlockEnumerationRecord*& buffer,
                              uint32_t& size, uint32_t& handle) const
{
//    FontBlock* block = List::head(); <- Norcroft doesn't like the shorthand.

    FontBlock* block = Utils::List<FontBlock>::head();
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
            size += sizeof(FontBlockEnumerationRecord);
            handle++;
            block = block->next();
        }

        if (block == nullptr)
            handle = 0;

        return;
    }

    while (block != nullptr) {
        if (size < sizeof(FontBlockEnumerationRecord))
            return;

        buffer->riscosName = block->riscos();
        buffer->alienName = block->alien();
        buffer->word = block->word();

        buffer++;
        size -= sizeof(FontBlockEnumerationRecord);
        handle++;
        block = block->next();
    }

    handle = 0;
}

FontBlock*
FontBlockList::head() const
{
    // Norcroft doesn't like the shorthand (see enumerate)
    return Utils::List<FontBlock>::head();
}

// `selectjob_copyfontlist`
// Copy the current global font list and allocate it to the current job,
// this is required so that the global list can be removed and not disturb
// the local one to this job.  Copying the blocks results in them being linked
// in the wrong order.
MyError FontBlockList::duplicate(FontBlockList& other)
{
    for (const FontBlock* block = other.head();
         block != nullptr;
         block = block->next())
    {
        FontBlock* clone = block->clone();
        if (clone == nullptr)
            return MyError::OOM();

        addTail(clone);
    }

    return nullptr;
}
