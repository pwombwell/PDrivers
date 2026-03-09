#pragma once

#include "RLib/List.h"

struct DeclaredFont {
    DeclaredFont* m_next;
    uint32_t flags;

    uint8_t* chars() const { return (uint8_t*)this + sizeof(*this); }
};

typedef List<DeclaredFont> DeclaredFontList;
