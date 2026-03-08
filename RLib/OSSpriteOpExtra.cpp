#include "OSSpriteOp.h"

#include "swis.h"

enum {
    SpriteReason_InitSpriteArea       = 0x09,
    SpriteReason_DeleteSprite         = 0x19,
    SpriteReason_SwitchOutputToMask   = 0x3D
};

OSSpriteOp::VDUContext::VDUContext()
{
    unset();
}

void OSSpriteOp::VDUContext::setToScreen()
{
    // Values from PDriver/Header.s: setscreenparams
    u.v[0] = Sprite::AreaValue_UserPtr + SpriteReason_SwitchOutputToSprite;
    u.v[1] = 0;
    u.v[2] = 0;
    u.v[3] = 1;
}

Error* OSSpriteOp::VDUContext::restore() const
{
    if (isUnset())
        return nullptr;

    return _swix(OS_SpriteOp, _INR(0,3), u.v[0], u.v[1], u.v[2], u.v[3]);
}

Error* OSSpriteOp::xinitSpriteArea(Sprite::AreaValue areaValue,
                                   Sprite::Area* area)
{
    return _swix(OS_SpriteOp,
                 _INR(0,1),
                 uint32_t(areaValue) | SpriteReason_InitSpriteArea,
                 uint32_t(area));
}

Error* OSSpriteOp::xcreateSprite(const Sprite::Selector& selector,
                                 bool createPalette, int width, int height,
                                 OS::Mode mode)
{
    return xcreateSprite(selector.areaValue(),
                         (Sprite::Area*)selector.area(),
                         selector.id().name(),
                         createPalette,
                         width,
                         height,
                         mode);
}

Error* OSSpriteOp::xselectSprite(const Sprite::Selector& selector,
                                 Sprite::Header*& header)
{
    return xselectSprite(selector.areaValue(), selector.area(),
                         selector.id(), header);
}

Error* OSSpriteOp::xdeleteSprite(const Sprite::Selector& selector)
{
    return _swix(OS_SpriteOp,
                 _INR(0,2),
                 uint32_t(selector.areaValue()) | SpriteReason_DeleteSprite,
                 uint32_t(selector.area()),
                 uint32_t(selector.id().name()));
}

Error* OSSpriteOp::xcreateMask(const Sprite::Selector& selector)
{
    return xcreateMask(selector.areaValue(),
                       (Sprite::Area*)selector.area(),
                       selector.id());
}

Error* OSSpriteOp::xputSpriteUserCoords(const Sprite::Selector& selector,
                                        int x, int y, OS::Action action)
{
    return xputSpriteUserCoords(selector.areaValue(), selector.area(),
                                selector.id(), x, y, action);
}

Error* OSSpriteOp::xreadPalette(const Sprite::Selector& selector,
                                Sprite::Palette& palette, OS::Mode& mode)
{
    int size;
    Sprite::PaletteBase* base;
    Error* err = xreadPaletteSize(selector.areaValue(), selector.area(),
                                  selector.id(), size, base, mode);
    if (err != nullptr)
        return err;

    if (!Sprite::Palette::isValidPaletteSize(size)) {
        palette.invalidate();
        return nullptr;
    }

    palette = Sprite::Palette(base, uint32_t(size) / sizeof(*base));
    return nullptr;
}

Error* OSSpriteOp::xreadSpriteInfo(const Sprite::Selector& selector,
                                   int& width, int& height, bool& mask,
                                   OS::Mode& mode)
{
    return xreadSpriteInfo(selector.areaValue(), selector.area(), selector.id(),
                           width, height, mask, mode);
}

Error* OSSpriteOp::xplotMaskScaled(const Sprite::Selector& selector,
                                   int x, int y, OS::Factors const& factors)
{
    return xplotMaskScaled(selector.areaValue(), selector.area(), selector.id(),
                           x, y, &factors);
}

Error* OSSpriteOp::xplotMaskScaled(const Sprite::Selector& selector, int x, int y)
{
    return xplotMaskScaled(selector.areaValue(), selector.area(), selector.id(),
                           x, y, nullptr);
}

Error* OSSpriteOp::xswitchOutputToSprite(const Sprite::Selector& selector,
                                         OSSpriteOp::SaveArea* saveArea,
                                         VDUContext& context)
{
    int word0;
    int word1;
    int word2;
    int word3;
    Error* err = xswitchOutputToSprite(selector.areaValue(), selector.area(),
                                       selector.id(), saveArea,
                                       word0, word1, word2, word3);
    if (err != nullptr)
        return err;

    context.setRaw(uint32_t(word0), uint32_t(word1),
                   uint32_t(word2), uint32_t(word3));
    return nullptr;
}

Error* OSSpriteOp::xswitchOutputToMask(const Sprite::Selector& selector,
                                       OSSpriteOp::SaveArea* saveArea,
                                       VDUContext& context)
{
    int word0;
    int word1;
    int word2;
    int word3;
    Error* err = xswitchOutputToMask(selector.areaValue(), selector.area(),
                                     selector.id(), saveArea,
                                     word0, word1, word2, word3);
    if (err != nullptr)
        return err;

    context.setRaw(uint32_t(word0), uint32_t(word1),
                   uint32_t(word2), uint32_t(word3));
    return nullptr;
}
