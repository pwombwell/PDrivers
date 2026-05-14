#ifndef RLIBX_FONT_READDEFN_H
#define RLIBX_FONT_READDEFN_H

#include "RLib/RLib.h"

#include "Identifier.h"
#include "PointSize.h"

#include "RLibX/Utils/CtrlStringView.h"

namespace riscos { namespace Font {

class ReadDefn {
public:
    ReadDefn();
    ~ReadDefn();

    MyError init(FontHandle handle);

    Identifier getIdentifier() const {
        Utils::CtrlStringView buffer(m_buffer);
        return Identifier(buffer.view());
    }
    Font::PointSize pointsX() const { return m_pointsX; }
    Font::PointSize pointsY() const { return m_pointsY; }

private:
    char*           m_buffer;

    Font::PointSize m_pointsX;
    Font::PointSize m_pointsY;
    uint32_t        m_dpiX;
    uint32_t        m_dpiY;
    uint32_t        m_age;
    uint32_t        m_usageCount;
};

} } // namespace riscos::Font

#endif
