#include "Core/PDriver.h"

#include "GlyphUnicodeMap.h"

namespace PDFFont {

GlyphUnicodeMap::GlyphUnicodeMap()
{
    for (uint32_t i = 0; i < PageCount; ++i)
        m_pages[i] = nullptr;
}

GlyphUnicodeMap::~GlyphUnicodeMap()
{
    clear();
}

uint32_t GlyphUnicodeMap::missing()
{
    return 0xffffffffu;
}

void GlyphUnicodeMap::clear()
{
    for (uint32_t i = 0; i < PageCount; ++i) {
        delete[] m_pages[i];
        m_pages[i] = nullptr;
    }
}

uint32_t* GlyphUnicodeMap::pageForCode(uint32_t glyphCode, bool create)
{
    if (glyphCode > 0xffff)
        return nullptr;

    uint32_t pageIndex = glyphCode >> 8;
    uint32_t* page = m_pages[pageIndex];
    if (page != nullptr || !create)
        return page;

    page = new uint32_t[PageSize];
    if (page == nullptr)
        return nullptr;

    for (uint32_t i = 0; i < PageSize; ++i)
        page[i] = missing();

    m_pages[pageIndex] = page;
    return page;
}

bool GlyphUnicodeMap::set(uint32_t glyphCode, uint32_t unicode)
{
    if (unicode == missing())
        return false;

    uint32_t* page = pageForCode(glyphCode, true);
    if (page == nullptr)
        return false;

    page[glyphCode & 0xff] = unicode;
    return true;
}

bool GlyphUnicodeMap::get(uint32_t glyphCode, uint32_t& unicode) const
{
    if (glyphCode > 0xffff)
        return false;

    const uint32_t* page = m_pages[glyphCode >> 8];
    if (page == nullptr)
        return false;

    uint32_t value = page[glyphCode & 0xff];
    if (value == missing())
        return false;

    unicode = value;
    return true;
}

} // namespace PDFFont
