#include "DeclaredFont.h"

#include "RLibX/Utils/CtrlStringView.h"

DeclaredFont* DeclaredFont::create(const char* nameIn, DeclareFont_Flag flags)
{
    Utils::CtrlStringView name(nameIn);

    DeclaredFont* self = new DeclaredFont;
    if (!self || !self->m_name.init(name)) {
        delete self;
        return nullptr;
    }

    self->m_flags = flags;

    return self;
}
