#include "OSSpriteOExtra.h"


// SWIs -----------------------------------------------------------------------
Error* xselectSprite(const SpriteLocation& location, Header*& header)
{
    return xselectSprite(location.m_flags, location.m_area, location.m_id, header);
}

Error* xreadPaletteSize(const SpriteLocation& location, int& size, Sprite::Palette*& palette, OS::Mode& mode)
{
    return xreadPaletteSize(location.m_flags, location.m_area, location.m_id, size, palette, mode);
}

Error* xreadSpriteInfo(const SpriteLocation& location, 
                       int& width, int& height, bool& mask, OS::Mode& mode)
{
    return xreadSpriteInfo(location.m_flags, location.m_area, location.m_id,
                           width, height, mask, mode);
}
