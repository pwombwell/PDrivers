#include "PDriver.h"
#include "FontBlock.h"

#include "MsgCode.h"
#include "Workspace.h"

#include <string.h>

FontBlock* FontBlock::create(size_t size, FontBlockWord word)
{
    // Can't use 'new' as there's extra data hanging off the end.
    FontBlock* block = (FontBlock*)malloc(size);
    if (!block)
        return nullptr;

    block->m_next = nullptr;
    block->m_size = size;
    block->m_word = word;

    return block;
}

FontBlock* FontBlock::create(CtrlString riscos,
                             CtrlString alien,
                             FontBlockWord word)
{
    uint32_t riscosLen = riscos.size();
    uint32_t alienLen = alien.size();
    uint32_t total = (uint32_t)sizeof(FontBlock) + riscosLen + alienLen;

    FontBlock* block = create(total, word);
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
    FontBlock* block = create(m_size, m_word);
    if (!block)
        return nullptr;

    uint32_t dataLen = m_size - sizeof(FontBlock);
    memcpy(block + 1, this + 1, dataLen);

    if (m_alienName == nullptr) {
        block->m_alienName = nullptr;
    } else {
        ptrdiff_t alienOffset = m_alienName - (const char*)this;
        block->m_alienName = ((char*)block) + alienOffset;
    }

    return block;
}

bool FontBlock::matchesRiscosName(CtrlString riscosName) const
{
    return CtrlString(riscos()).equalsIgnoreCase(riscosName);
}

FontBlock* FontBlockList::findByRiscosName(CtrlString riscosName) const
{
    FontBlock* block = head();
    while (block != nullptr) {
        if (block->matchesRiscosName(riscosName))
            return block;

        block = block->next();
    }

    return nullptr;
}

MyError FontBlockList::addFont(CoreWS& ws, const FontBlockAddRequest& request)
{
    FontBlock* existing = findByRiscosName(request.riscosName);
    if (existing != nullptr) {
        if (!!(request.addFlags & FontBlockAddFlag_OverwriteExisting)) {
            // Attempt to release the block containing duplicate.
            remove(existing);
            // Attempt to add again and hope that it.
            return addFont(ws, request);
        }

        return ws.messages.lookupError(ErrorBlock_PrintNoDuplicates);
    }

    FontBlock* newBlock = nullptr;
    newBlock = FontBlock::create(request.riscosName,
                                 request.alienName,
                                 request.word);
    if (newBlock == nullptr)
        return MyError::OOM();

    addHead(newBlock);
    return nullptr;
}

void FontBlockList::enumerate(FontBlockEnumeration& enumeration) const
{
    uint32_t handle = enumeration.handle;
    FontBlock* block = head();
    uint32_t skip = handle;

    while (skip > 0 && block != nullptr) {
        block = block->next();
        skip--;
    }
    if (skip > 0)
        return;

    if (block == nullptr) {
        enumeration.handle = 0;
        return;
    }

    FontBlockEnumerationRecord* buffer = enumeration.buffer;
    uint32_t size = enumeration.remainingSize;

    if (buffer == nullptr) {
        while (block != nullptr) {
            size += sizeof(FontBlockEnumerationRecord);
            handle += 1;
            block = block->next();
        }
        enumeration.remainingSize = size;
        enumeration.handle = 0;
        return;
    }

    while (block != nullptr && size >= sizeof(FontBlockEnumerationRecord)) {
        buffer->riscosName = block->riscos();
        buffer->alienName = block->alien();
        buffer->word = block->word();

        buffer += 1;
        size -= sizeof(FontBlockEnumerationRecord);
        handle += 1;
        block = block->next();
    }

    enumeration.buffer = buffer;
    enumeration.remainingSize = size;
    enumeration.handle = (block != nullptr) ? handle : 0;
}
