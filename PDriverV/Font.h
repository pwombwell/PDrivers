#pragma once

#include "Core/PDriver.h"
#include "kernel.h"

struct DeclaredFont {
    DeclaredFont* next;
    uint32_t flags;

    uint8_t* chars() const { return (uint8_t*)this + sizeof(*this); }
};

class DeclaredFontList {
public:
    void init() { m_head = nullptr; }
    DeclaredFont* head() const { return m_head; }
    void addHead(DeclaredFont* node) {
        node->next = m_head;
        m_head = node;
    }
    _kernel_oserror* empty();

private:
    DeclaredFont* m_head;
};
