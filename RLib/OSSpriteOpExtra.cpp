#include "OSSpriteOExtra.h"


Error* VDUContext::restoreOutput() const
{
    return _swix(OS_SpriteOp, _INR(0-3), v[0], v[1], v[2], v[3]);
}

// SWIs -----------------------------------------------------------------------
Error* xselectSprite(const Sprite::Selector& location, Header*& header)
{
    return xselectSprite(location.m_flags, location.m_area, location.m_id, header);
}

Error* xreadPaletteSize(const SpriteLocation& location, Sprite::Palette& palette, OS::Mode& mode)
{
    return xreadPaletteSize(location.m_flags, location.m_area, location.m_id, size, palette, mode);
}

Error* xreadSpriteInfo(const SpriteLocation& location, 
                       int& width, int& height, bool& mask, OS::Mode& mode)
{
    return xreadSpriteInfo(location.m_flags, location.m_area, location.m_id,
                           width, height, mask, mode);
}
