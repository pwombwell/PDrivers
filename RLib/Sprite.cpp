#include "Sprite.h"

// Sprite::Area ---------------------------------------------------------------
_kernel_oserror* Sprite::Area::initialise(uint32_t size, size_t extensions)
{
    m_size = size;
    m_first = sizeof(Area) + extensions;

    return OSSpriteOp::initialiseArea(Sprite::AreaValue_UserPtr, *this);
}

void Sprite::Area::initialiseCheekily(uint32_t size, size_t extensions)
{
    m_size = size;
    m_spriteCount = 0;
    m_first = sizeof(Area) + extensions;
    m_used = m_first;
}

// Sprite::Selector -----------------------------------------------------------
bool Sprite::Selector::isSystemSprite() const {
    return !(m_areaValue & (OSSpriteOp::Flags_Ptr | OSSpriteOp::Flags_UserArea));
}

// Given a standard set of R0-R2 SpriteOp entry values, obtain the sprite's
// control block address.
//
// System sprite pool needs special attention due to the fact the
// SpriteReason_SelectSprite refuses to return the sprite address for
// sprites in the system pool.
//
// In: R0: SpriteOp reason code (bits 8 and 9 used)
//     R1: may be a pointer to a sprite pool depending on bits 8 and 9 of R0
//     R2: pointer to a sprite or sprite name depending on bits 8 and 9 of R0
// Out:R0: a different SpriteOp reason code but with the same values in bits 8 and 9
//     R1: pointer to the sprite pool
//     R2: pointer to the sprite control block
Error* Sprite::Selector::resolve() {
    if (isSystemSprite()) {
        void *sysArea;
        int size, sizeLimit;
        if ((err = OS::xreadDynamicArea(3, sysArea, size, sizeLimit)) != nullptr)
            return err;
        
        // Convert system area to a pointer so APIs think its ours.
        m_area = (const Sprite::Area *)sysArea;
        m_areaValue = OSSpriteOp::Flags(areaValue | OSSpriteOp::Flags_UserArea);
    }

    // Convert id to a pointer.
    Sprite::Header* header;
    if ((err = OSSpriteOp::xselectSprite(areaValue, area, id,
                                          header)) != nullptr)
        return err;

    id = header;

    return nullptr;
}

Header* Sprite::Selector::getHeader() const {
    if ((m_flags & OSSpriteOp::Flags_Ptr) == 0)
        return nullptr;

    return m_id.toHeader();
}

// Sprite::Info ---------------------------------------------------------------
Error* Sprite::Info::set(const Sprite::Selector& sprite)
{
    Error* err = xreadSpriteInfo(sprite.areaValue(), sprite.area(), sprite.id(),
                                 m_size.width, m_size.height,
                                 m_maskExists, m_mode);
    if (err)
        return err;    

    return nullptr;
}
