#include "PDriver.h"
#include "FontBlock.h"

#include "MsgCode.h"
#include "Workspace.h"

#include <string.h>

FontBlock* FontBlock::create(CtrlString riscos,
                             CtrlString alien,
                             FontBlockResourceFlags flags)
{
    uint32_t riscosLen = riscos.size();
    uint32_t alienLen = alien.size();
    uint32_t total = (uint32_t)sizeof(FontBlock) + riscosLen + alienLen;

    void* block = malloc(total);
    if (!block)
        return nullptr;

    FontBlock* self = (FontBlock*)block;
    self->m_next = nullptr;
    self->m_size = total;
    self->m_flags = flags;

    char* riscosDst = (char*)(self+1);
    if (riscosLen != 0)
        riscos.copyAsNul(riscosDst);

    char* alienDst = riscosDst + riscosLen;
    self->m_alienName = alienDst;
    if (alienLen != 0)
        alien.copyAsNul(alienDst);

    return self;
}

// `selectjob_copyfontsloop`
FontBlock* FontBlock::clone() const
{
    // FontBlock has two strings appended past it.
    char* dst = (char*)malloc(m_size);
    if (!dst)
        return nullptr;

    // Use placement-new to initialise the start of the block as a FontBlock.
    FontBlock* block = (FontBlock*)dst;

    ptrdiff_t alienOffset = m_alienName - (char*)this;

    block->m_next = nullptr;
    block->m_size = m_size;
    block->m_flags = m_flags;
    block->m_alienName = dst + alienOffset;

    uint32_t dataLen = m_size - sizeof(FontBlock);
    memcpy(block + 1, this + 1, dataLen);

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

MyError FontBlockList::addFont(CoreWS& ws,
                                        const FontBlockAddRequest& request)
{
    FontBlock* existing = findByRiscosName(request.riscosName);
    if (existing != nullptr) {
        if (request.addFlags.contains(FontBlockAddFlags::Bit_OverwriteExisting))
            return remove(existing);

        return ws.messages.lookupSingle(ErrorBlock_PrintNoDuplicates);
    }

    FontBlock* newBlock = nullptr;
    newBlock = FontBlock::create(request.riscosName,
                                             request.alienName,
                                             request.resourceFlags);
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
        buffer->flags = block->rawFlags();

        buffer += 1;
        size -= sizeof(FontBlockEnumerationRecord);
        handle += 1;
        block = block->next();
    }

    enumeration.buffer = buffer;
    enumeration.remainingSize = size;
    enumeration.handle = (block != nullptr) ? handle : 0;
}
