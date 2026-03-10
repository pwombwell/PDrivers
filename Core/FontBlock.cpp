#include "PDriver.h"
#include "FontBlock.h"

#include "MsgCode.h"

#include <string.h>

_kernel_oserror* FontBlock::create(CtrlString riscos,
                                   CtrlString alien,
                                   FontBlockResourceFlags flags,
                                   FontBlock*& newBlock)
{
    newBlock = nullptr;

    uint32_t riscosLen = riscos.size();
    uint32_t alienLen = alien.size();
    uint32_t total = (uint32_t)sizeof(FontBlock) + riscosLen + alienLen;

    void* block = nullptr;
    _kernel_oserror* err = rma_claim(total, block);
    if (err)
        return err;

    FontBlock* self = (FontBlock*)block;
    self->m_next = nullptr;
    self->m_size = total;
    self->m_flags = flags;

    char* riscosDst = (char*)self->riscos(); // const cast. yum.
    if (riscosLen != 0)
        riscos.copyAsNul(riscosDst);

    char* alienDst = riscosDst + riscosLen;
    self->m_alienName = alienDst;
    if (alienLen != 0)
        alien.copyAsNul(alienDst);

    newBlock = self;
    return nullptr;
}

_kernel_oserror* FontBlock::copy(FontBlock*& newBlock) const
{
    newBlock = nullptr;

    void* block = nullptr;
    _kernel_oserror* err = rma_claim(m_size, block);
    if (err)
        return err;

    FontBlock* dst = (FontBlock*)block;
    uintptr_t alienOffset = (uintptr_t)m_alienName - (uintptr_t)this;

    dst->m_next = nullptr;
    dst->m_size = m_size;
    dst->m_flags = m_flags;
    dst->m_alienName = (char*)dst + alienOffset;

    uint32_t dataLen = m_size - (uint32_t)sizeof(FontBlock);
    memcpy((uint8_t*)dst + sizeof(FontBlock),
           (const uint8_t *)this + sizeof(FontBlock),
           dataLen);

    newBlock = dst;
    return nullptr;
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

_kernel_oserror* FontBlockList::addFont(CoreWS& ws,
                                        const FontBlockAddRequest& request)
{
    FontBlock* existing = findByRiscosName(request.riscosName);
    if (existing != nullptr) {
        if (request.addFlags.contains(FontBlockAddFlags::Bit_OverwriteExisting))
            return remove(existing);

        return LookupSingle(ws, ErrorBlock_PrintNoDuplicates);
    }

    FontBlock* newBlock = nullptr;
    _kernel_oserror* err = FontBlock::create(request.riscosName,
                                             request.alienName,
                                             request.resourceFlags,
                                             newBlock);
    if (err != nullptr)
        return err;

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
        buffer->riscosName = (uint32_t)(uintptr_t)block->riscos();
        buffer->alienName = (uint32_t)(uintptr_t)block->alien();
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
