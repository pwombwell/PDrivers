#include "OSSpriteOExtra.h"

// SpriteLocation -------------------------------------------------------------
bool SpriteLocation::isSystemSprite() const {
    return !(m_areaValue & (OS_SpriteOp::Flags_Ptr | OS_SpriteOp::Flags_UserArea));
}

Error* SpriteLocation::resolve() {
    if (isSystemSprite()) {
        void *sysArea;
        int size, sizeLimit;
        if ((err = OS::xreadDynamicArea(3, sysArea, size, sizeLimit)) != nullptr)
            return err;
        
        // Convert system area to a pointer so APIs think its ours.
        m_area = (const OS_SpriteOp::Area *)sysArea;
        m_areaValue = OS_SpriteOp::Flags(areaValue | OS_SpriteOp::Flags_UserArea);
    }

    // Convert id to a pointer.
    OS_SpriteOp::Header* header;
    if ((err = OS_SpriteOp::xselectSprite(areaValue, area, id,
                                          header)) != nullptr)
        return err;

    id = header;

    return nullptr;
}

Header* SpriteLocation::getHeader() const {
    if ((m_flags & OS_SpriteOp::Flags_Ptr) == 0)
        return nullptr;

    return m_id.toHeader();
}

Error* SpriteInfo::set(const SpriteLocation& sprite)
{
    SpriteInfo info;

    Error* err = xreadSpriteInfo(sprite.areaValue(), sprite.area(), sprite.id(),
                                 m_width, m_height,
                                 m_maskExists, m_mode);
    if (err)
        return err;    

    return SpriteInfo()
}

// SWIs -----------------------------------------------------------------------
Error* xselectSprite(const SpriteLocation& location, Header*& header)
{
    return xselectSprite(location.m_flags, location.m_area, location.m_id, header);
}

Error* xreadPaletteSize(const SpriteLocation& location, int& size, OS::SpritePalette*& palette, OS::Mode& mode)
{
    return xreadPaletteSize(location.m_flags, location.m_area, location.m_id, size, palette, mode);
}

Error* xreadSpriteInfo(const SpriteLocation& location, 
                       int& width, int& height, bool& mask, OS::Mode& mode)
{
    return xreadSpriteInfo(location.m_flags, location.m_area, location.m_id,
                           width, height, mask, mode);
}
