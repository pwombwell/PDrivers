#ifndef RLIBX_FONT_READDEFN_H
#define RLIBX_FONT_READDEFN_H

#include "RLib/RLib.h"

#include "Identifier.h"

namespace riscos { namespace Font {

class ReadDefn {
public:
    ReadDefn();
    ~ReadDefn();

    MyError init(FontHandle handle);

    Identifier getIdentifier() { return Identifier(m_buffer); }

private:
    char*       m_buffer;

    uint32_t    m_pointsX; // x16
    uint32_t    m_pointsY; // x16
    uint32_t    m_dpiX;
    uint32_t    m_dpiY;
    uint32_t    m_age;
    uint32_t    m_usageCount;
};

} } // namespace riscos::Font

#endif
