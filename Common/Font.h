#pragma once

#include "Core/PDriver.h"
#include "RLibX/Utils/List.h"

#include <stdint.h>

struct DeclaredFont {
    DeclaredFont*       m_next;
    DeclareFont_Flag    flags;

    char* chars() const { return (char*)this + sizeof(*this); }
};

typedef riscos::Utils::List<DeclaredFont> DeclaredFontList;
