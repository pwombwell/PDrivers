#ifndef CORE_FONTBLOCK_H
#define CORE_FONTBLOCK_H

#include <stdint.h>

#include "kernel.h"

class FontBlockList;

/* MiscOp add-font block header.
 * Followed immediately by two variable-length strings:
 *  - RISC OS name (control-terminated on input, stored NUL-terminated)
 *  - alien name (stored NUL-terminated)
 */
class FontBlock {
public:
    static _kernel_oserror* create(const char* riscos,
                                   const char* alien,
                                   uint32_t flags,
                                   FontBlock*& newBlock);

    _kernel_oserror* copy(FontBlock*& newBlock) const;

    const char* riscos() const { return (const char *)this + sizeof(*this); }
    const char* alien() const { return m_alienName; }

    uint32_t flags() const { return m_flags; }
    uint32_t size() const { return m_size; }

    FontBlock* next() const { return m_next; }

private:
    friend class FontBlockList;

    static uint32_t strlenCtrl(const char *s);
    static void copyCtrl(char *dst, const char *src);

    /* Keep field order aligned with the original assembly header layout. */
    FontBlock*  m_next;
    uint32_t    m_size;
    uint32_t    m_flags;
    char*       m_alienName;
};

class FontBlockList {
public:
    void init() { m_head = nullptr; }
    _kernel_oserror *empty();
    _kernel_oserror *copy(FontBlockList &newList) const;
    _kernel_oserror *remove(FontBlock *target);
    void addHead(FontBlock *block);

    FontBlock *head() const { return m_head; }

private:
    FontBlock *m_head;
};

#endif
