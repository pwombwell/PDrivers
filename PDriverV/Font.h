#pragma once

#include "Core/PDriver.h"

struct DeclaredFont {
    DeclaredFont* next;
    uint32_t flags;

    uint8_t* chars() const { return (uint8_t*)this + sizeof(*this); }
};
