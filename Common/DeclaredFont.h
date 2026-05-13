#pragma once

#include "Core/PDriver.h"
#include "RLibX/Utils/List.h"
#include "RLibX/Utils/String.h"

#include <stdint.h>

// Not all PDrivers need a list of fonts used in the document.
class DeclaredFont {
public:
    static DeclaredFont* create(const char* name, DeclareFont_Flag flags);

    const Utils::String& name() const { return m_name; }
    DeclareFont_Flag flags() const { return m_flags; }

private:
    DeclaredFont() : m_next(nullptr) {}

private:
    Utils::String       m_name;
    DeclareFont_Flag    m_flags;

public:
    DeclaredFont*       m_next;
};

typedef riscos::Utils::List<DeclaredFont> DeclaredFontList;
