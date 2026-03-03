#include "PDriver.h"
#include "FontBlock.h"

#include <string.h>

// Returned length includes terminator!
uint32_t FontBlock::strlenCtrl(const char *s)
{
    if (!s)
        return 0;

    uint32_t len = 0u;
    for (;;) {
        if ((uint8_t)s[len++] < 32u) {
            break;
        }
    }
    return len;
}

void FontBlock::copyCtrl(char *dst, const char *src)
{
    for (;;) {
        uint8_t ch = (uint8_t)*src++;
        if (ch < 32u) {
            *dst = '\0';
            break;
        }
        *dst++ = (char)ch;
    }
}

_kernel_oserror *FontBlock::create(const char *riscos,
                                   const char *alien,
                                   uint32_t flags,
                                   FontBlock *&newBlock)
{
    newBlock = nullptr;

    uint32_t riscosLen = strlenCtrl(riscos);
    uint32_t alienLen = strlenCtrl(alien);
    uint32_t total = (uint32_t)sizeof(FontBlock) + riscosLen + alienLen;

    void *block = nullptr;
    _kernel_oserror *err = rma_claim(total, block);
    if (err)
        return err;

    FontBlock *self = (FontBlock *)block;
    self->m_next = nullptr;
    self->m_size = total;
    self->m_flags = flags;

    char *riscosDst = (char *)self->riscos();
    if (riscosLen != 0)
        copyCtrl(riscosDst, riscos);

    char *alienDst = riscosDst + riscosLen;
    self->m_alienName = alienDst;
    if (alienLen != 0)
        copyCtrl(alienDst, alien);

    newBlock = self;
    return nullptr;
}

_kernel_oserror *FontBlock::copy(FontBlock *&newBlock) const
{
    newBlock = nullptr;

    void *block = nullptr;
    _kernel_oserror *err = rma_claim(m_size, block);
    if (err)
        return err;

    FontBlock *dst = (FontBlock *)block;
    uintptr_t alienOffset = (uintptr_t)m_alienName - (uintptr_t)this;

    dst->m_next = nullptr;
    dst->m_size = m_size;
    dst->m_flags = m_flags;
    dst->m_alienName = (char *)dst + alienOffset;

    uint32_t dataLen = m_size - (uint32_t)sizeof(FontBlock);
    memcpy((uint8_t *)dst + sizeof(FontBlock),
           (const uint8_t *)this + sizeof(FontBlock),
           dataLen);

    newBlock = dst;
    return nullptr;
}

_kernel_oserror *FontBlockList::empty()
{
    FontBlock *block = m_head;
    m_head = nullptr;

    while (block != nullptr) {
        FontBlock *next = block->m_next;
        _kernel_oserror *err = rma_free(block);
        if (err)
            return err;
        block = next;
    }

    return nullptr;
}

_kernel_oserror *FontBlockList::copy(FontBlockList &newList) const
{
    _kernel_oserror *err = newList.empty();
    if (err)
        return err;

    FontBlock *src = m_head;
    while (src != nullptr) {
        FontBlock *dst = nullptr;
        err = src->copy(dst);
        if (err) {
            (void)newList.empty();
            return err;
        }

        newList.addHead(dst);
        src = src->m_next;
    }

    return nullptr;
}

_kernel_oserror *FontBlockList::remove(FontBlock *target)
{
    if (!target)
        return nullptr;

    FontBlock **link = &m_head;
    FontBlock *block = m_head;
    while (block != nullptr) {
        if (block == target) {
            *link = block->m_next;
            return rma_free(block);
        }

        link = &block->m_next;
        block = block->m_next;
    }

    return nullptr;
}

void FontBlockList::addHead(FontBlock *block)
{
    if (!block)
        return;
    block->m_next = m_head;
    m_head = block;
}
