#include "Sprite.h"

#include "OSSpriteOp.h"

// Sprite::Area ---------------------------------------------------------------
_kernel_oserror* Sprite::Area::initialise(uint32_t size, size_t extensions)
{
    m_size = size;
    Error* err = OSSpriteOp::xinitSpriteArea(Sprite::AreaValue_UserName, this);
    if (err != nullptr)
        return err;

    m_first = sizeof(Area) + extensions;
    m_used = m_first;

    return nullptr;
}

void Sprite::Area::initialiseCheekily(uint32_t size, size_t extensions)
{
    m_size = size;
    m_spriteCount = 0;
    m_first = sizeof(Area) + extensions;
    m_used = m_first;
}

// Sprite::Selector -----------------------------------------------------------
Sprite::Selector::Selector()
    : m_areaValue(AreaValue_System)
    , m_area(nullptr)
    , m_id((Header*)nullptr)
{
}

bool Sprite::Selector::isSystemSprite() const
{
    return m_areaValue == AreaValue_System;
}

Error* Sprite::Selector::resolve(ResolvedSelector& out) const
{
    const Area* area = m_area;
    AreaValue areaValue = m_areaValue;

    if (areaValue == AreaValue_UserPtr) {
        out = ResolvedSelector(area, m_id.header());
        return nullptr;
    }

    if (isSystemSprite()) {
        void* sysArea;
        int size;
        int sizeLimit;
        Error* err = OS::xreadDynamicArea(3, sysArea, size, sizeLimit);
        if (err != nullptr)
            return err;

        area = (const Area*)sysArea;
        areaValue = AreaValue_UserName;
    }

    Header* header;
    Error* err = OSSpriteOp::xselectSprite(areaValue, area, m_id, header);
    if (err != nullptr)
        return err;

    out = ResolvedSelector(area, header);
    return nullptr;
}

// Sprite::Info ---------------------------------------------------------------
Error* Sprite::Info::get(const Sprite::Selector& sprite)
{
    int width;
    int height;
    bool hasMask;
    OS::Mode mode;
    Error* err = OSSpriteOp::xreadSpriteInfo(sprite, width, height, hasMask, mode);
    if (err != nullptr)
        return err;

    m_size.width = uint32_t(width);
    m_size.height = uint32_t(height);
    m_mode = mode;
    m_hasMask = hasMask;
    return nullptr;
}
