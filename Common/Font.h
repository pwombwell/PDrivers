#pragma once

#include "RLibX/Utils/List.h"

#include <stdint.h>

struct DeclaredFont {
    DeclaredFont* m_next;
    uint32_t flags;

    uint8_t* chars() const { return (uint8_t*)this + sizeof(*this); }
};

typedef riscos::Utils::List<DeclaredFont> DeclaredFontList;
