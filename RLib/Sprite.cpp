#include "Sprite.h"

#include "Constants/Sprite.h"
#include "OSLib/OSSpriteOp.h"

#include "swis.h"

namespace Sprite {

Type ModeWord::type() const
{
    return isRO5() ? to5().type() : to3().type();
}

uint16_t ModeWord::dpiH() const
{
    return isRO5() ? to5().dpiH() : to3().dpiH();
}

uint16_t ModeWord::dpiV() const
{
    return isRO5() ? to5().dpiV() : to3().dpiV();
}

uint8_t ModeWord::eigX() const
{
    return isRO5() ? to5().eigX() : dpiToEig(to3().dpiH());
}

uint8_t ModeWord::eigY() const
{
    return isRO5() ? to5().eigY() : dpiToEig(to3().dpiV());
}

uint16_t ModeWord::modeFlags() const
{
    return isRO5() ? to5().modeFlags() : to3().modeFlags();
}

ModeWord ModeWord::fromModeWord3(Type type, uint16_t dpiH, uint16_t dpiV)
{
    return ModeWord3(type, dpiH, dpiV).modeWord();
}

ModeWord ModeWord::fromModeWord5(Type type, uint8_t eigX, uint8_t eigY,
                                 uint16_t modeFlags)
{
    return ModeWord5(type, eigX, eigY, modeFlags).modeWord();
}

ModeWord3 ModeWord::to3() const
{
    return ModeWord3(*this);
}

ModeWord5 ModeWord::to5() const
{
    return ModeWord5(*this);
}

// AreaView -----------------------------------------------------------
_kernel_oserror* AreaView::initialise(uint32_t size, size_t extensions)
{
    m_area->size = size;
    Error* err = xinitSpriteArea(AreaValue_UserName, m_area);
    if (err != nullptr)
        return err;

    m_area->first = sizeof(Area) + extensions;
    m_area->used = m_area->first;

    return nullptr;
}

void AreaView::initialiseCheekily(uint32_t size, size_t extensions)
{
    m_area->size = size;
    m_area->spriteCount = 0;
    m_area->first = sizeof(Area) + extensions;
    m_area->used = m_area->first;
}

// HeaderView ---------------------------------------------------------
bool HeaderView::hasPalette() const
{
    return Palette::isValidPaletteSize(paletteSize());
}

Palette HeaderView::palette() const
{
    return Palette(ptr());
}

// Selector -----------------------------------------------------------
Selector::Selector()
    : m_areaValue(AreaValue_System)
    , m_area(nullptr)
    , m_id((Header*)nullptr)
{
}

bool Selector::isSystemSprite() const
{
    return m_areaValue == AreaValue_System;
}

Error* Selector::resolve(ResolvedSelector& out) const
{
    Area* area = m_area;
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

        area = (Area*)sysArea;
        areaValue = AreaValue_UserName;
    }

    Header* header;
    Error* err = OSSpriteOp::xselectSprite(areaValue, area, m_id, header);
    if (err != nullptr)
        return err;

    out = ResolvedSelector(area, header);
    return nullptr;
}

// Info ---------------------------------------------------------------
Error* Info::get(const Selector& sprite)
{
    int width;
    int height;
    bool hasMask;
    OS::Mode mode;
    Error* err = xreadSpriteInfo(sprite, width, height, hasMask, mode);
    if (err != nullptr)
        return err;

    m_size.width = uint32_t(width);
    m_size.height = uint32_t(height);
    m_mode = mode;
    m_hasMask = hasMask;
    return nullptr;
}

// VDUContext ---------------------------------------------------------
void VDUContext::setToScreen()
{
    // Values from PDriver/Header.s: setscreenparams
    u.v[0] = AreaValue_UserPtr + SpriteReason_SwitchOutputToSprite;
    u.v[1] = 0;
    u.v[2] = 0;
    u.v[3] = 1;
}

Error* VDUContext::restore() const
{
    if (isUnset())
        return nullptr;

    return _swix(OS_SpriteOp, _INR(0,3), u.v[0], u.v[1], u.v[2], u.v[3]);
}

// ----------------------------------------------------------------------------
Error* xinitSpriteArea(AreaValue areaValue, Area* area)
{
    return _swix(OS_SpriteOp,
                 _INR(0,1),
                 uint32_t(areaValue) | SpriteReason_ClearSprites,
                 area);
}

Error* xcreateSprite(const Selector& selector,
                             bool createPalette, int width, int height,
                             OS::Mode mode)
{
    return OSSpriteOp::xcreateSprite(selector.areaValue(),
                         (Area*)selector.area(),
                         selector.id().name(),
                         createPalette,
                         width,
                         height,
                         mode);
}

Error* xselectSprite(const Selector& selector, Header*& header)
{
    return OSSpriteOp::xselectSprite(selector.areaValue(), selector.area(),
                         selector.id(), header);
}

Error* xdeleteSprite(const Selector& selector)
{
    return _swix(OS_SpriteOp,
                 _INR(0,2),
                 uint32_t(selector.areaValue()) | SpriteReason_DeleteSprite,
                 selector.area().ptr(),
                 selector.id().name());
}

Error* xcreateMask(const Selector& selector)
{
    return OSSpriteOp::xcreateMask(selector.areaValue(),
                         (Area*)selector.area(),
                         selector.id());
}

Error* xputSpriteUserCoords(const Selector& selector,
                                    int x, int y, OS::Action action)
{
    return OSSpriteOp::xputSpriteUserCoords(selector.areaValue(), selector.area(),
                                selector.id(), x, y, action);
}

Error* xreadPalette(const Selector& selector,
                            Palette& palette, OS::Mode& mode)
{
    int size;
    OS::PaletteBase* base;
    Error* err = OSSpriteOp::xreadPaletteSize(selector.areaValue(), selector.area(),
                                              selector.id(), size, base, mode);
    if (err != nullptr)
        return err;

    if (!Palette::isValidPaletteSize(size)) {
        palette.invalidate();
        return nullptr;
    }

    palette = Palette(base, uint32_t(size) / sizeof(*base));
    return nullptr;
}

Error* xreadSpriteInfo(const Selector& selector,
                               int& width, int& height, bool& mask,
                               OS::Mode& mode)
{
    return OSSpriteOp::xreadSpriteInfo(selector.areaValue(), selector.area(), selector.id(),
                           width, height, mask, mode);
}

Error* xreadSaveAreaSize(const Selector& selector, int& saveAreaBytes)
{
    return OSSpriteOp::xreadSaveAreaSize(selector.areaValue(), selector.area(),
                                         selector.id(), saveAreaBytes);
}

Error* xplotMaskScaled(const Selector& selector,
                               int x, int y, OS::Factors const& factors)
{
    return OSSpriteOp::xplotMaskScaled(selector.areaValue(), selector.area(), selector.id(),
                           x, y, &factors);
}

Error* xplotMaskScaled(const Selector& selector, int x, int y)
{
    return OSSpriteOp::xplotMaskScaled(selector.areaValue(), selector.area(), selector.id(),
                           x, y, nullptr);
}

Error* xswitchOutputToSprite(const Selector& selector,
                                     VDUSaveArea* saveArea,
                                     VDUContext& context)
{
    int word0;
    int word1;
    int word2;
    int word3;
    Error* err = OSSpriteOp::xswitchOutputToSprite(selector.areaValue(), selector.area(),
                                       selector.id(), saveArea,
                                       word0, word1, word2, word3);
    if (err != nullptr)
        return err;

    context.setRaw(uint32_t(word0), uint32_t(word1),
                   uint32_t(word2), uint32_t(word3));
    return nullptr;
}

Error* xswitchOutputToMask(const Selector& selector,
                                   VDUSaveArea* saveArea,
                                   VDUContext& context)
{
    int word0;
    int word1;
    int word2;
    int word3;
    Error* err = OSSpriteOp::xswitchOutputToMask(selector.areaValue(), selector.area(),
                                     selector.id(), saveArea,
                                     word0, word1, word2, word3);
    if (err != nullptr)
        return err;

    context.setRaw(uint32_t(word0), uint32_t(word1),
                   uint32_t(word2), uint32_t(word3));
    return nullptr;
}

Error* xremoveLeftHandWastage(const Selector& selector)
{
    return OSSpriteOp::xremoveLeftHandWastage(selector.areaValue(),
                                              selector.area(),
                                              selector.id());
}

} // namespace Sprite
