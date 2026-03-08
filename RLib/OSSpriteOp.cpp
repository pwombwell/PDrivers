#include "OSSpriteOp.h"

#include "swis.h"

enum {
    kSpriteReasonCreateSprite         = 0x0F,
    kSpriteReasonSelectSprite         = 0x18,
    kSpriteReasonCreateMask           = 0x1D,
    kSpriteReasonPutSpriteUserCoords  = 0x22,
    kSpriteReasonReadPaletteSize      = 0x25,
    kSpriteReasonReadSpriteSize       = 0x28,
    kSpriteReasonPlotMaskScaled       = 0x32,
    kSpriteReasonSwitchOutputToSprite = 0x3C,
    kSpriteReasonSwitchOutputToMask   = 0x3D
};

static uint32_t spriteIdValue(Sprite::Id id)
{
    return uint32_t(id.name()); // valid for either name or header.
}

Error* OSSpriteOp::xcreateSprite(Sprite::AreaValue areaValue, Sprite::Area* area,
                                 char const* spriteName, bool createPalette,
                                 int width, int height, OS::Mode mode)
{
    return _swix(OS_SpriteOp, _INR(0,6),
                 kSpriteReasonCreateSprite | areaValue, area,
                 spriteName, createPalette, width, height, mode.toNumber());
}

Error* OSSpriteOp::xselectSprite(Sprite::AreaValue areaValue,
                                 Sprite::Area const* area, Sprite::Id id,
                                 Sprite::Header*& header)
{
    return _swix(OS_SpriteOp, _INR(0,2) | _OUT(2),
                 kSpriteReasonSelectSprite | areaValue, area, id.header(),
                 &header);
}

Error* OSSpriteOp::xcreateMask(Sprite::AreaValue areaValue, Sprite::Area* area,
                               Sprite::Id id)
{
    return _swix(OS_SpriteOp, _INR(0,2),
                 kSpriteReasonCreateMask | areaValue, area, id.header());
}

Error* OSSpriteOp::xputSpriteUserCoords(Sprite::AreaValue areaValue,
                                        Sprite::Area const* area, Sprite::Id id,
                                        int x, int y, OS::Action action)
{
    return _swix(OS_SpriteOp, _INR(0,5),
                 kSpriteReasonPutSpriteUserCoords | areaValue, area, id.header(),
                 x, y, action);
}

Error* OSSpriteOp::xreadPaletteSize(Sprite::AreaValue areaValue,
                                    Sprite::Area const* area, Sprite::Id id,
                                    int& size, Sprite::PaletteBase*& palette,
                                    OS::Mode& mode)
{
    // OS::Mode is a uint32_t wrapper so this should be fine.
    return _swix(OS_SpriteOp, _INR(0,3) | _OUTR(3,5),
                 kSpriteReasonReadPaletteSize | areaValue, area, id.header(), -1,
                 &size, &palette, &mode);
}

Error* OSSpriteOp::xreadSpriteInfo(Sprite::AreaValue areaValue,
                                   Sprite::Area const* area, Sprite::Id id,
                                   int& width, int& height, bool& mask,
                                   OS::Mode& mode)
{
    return _swix(OS_SpriteOp, _INR(0,2) | _OUTR(3,6),
                 kSpriteReasonReadSpriteSize | areaValue, area, id.header(),
                 &width, &height, &mask, &mode);
}

Error* OSSpriteOp::xplotMaskScaled(Sprite::AreaValue areaValue,
                                   Sprite::Area const* area, Sprite::Id id,
                                   int x, int y, OS::Factors const* factors)
{
    return _swix(OS_SpriteOp, _INR(0,4) | _IN(6),
                 kSpriteReasonPlotMaskScaled | areaValue, area, id.header(),
                 x, y, factors);
}

Error* OSSpriteOp::xswitchOutputToSprite(Sprite::AreaValue areaValue,
                                         Sprite::Area const* area, Sprite::Id id,
                                         SaveArea* saveArea, int& context0,
                                         int& context1, int& context2,
                                         int& context3)
{
    return _swix(OS_SpriteOp, _INR(0,3) | _OUTR(0,3),
                 kSpriteReasonSwitchOutputToSprite | areaValue, area, id.header(),
                 saveArea,
                 &context0, &context1, &context2, &context3);
}

Error* OSSpriteOp::xswitchOutputToMask(Sprite::AreaValue areaValue,
                                       Sprite::Area const* area, Sprite::Id id,
                                       SaveArea* saveArea, int& context0,
                                       int& context1, int& context2,
                                       int& context3)
{
    return _swix(OS_SpriteOp, _INR(0,3) | _OUTR(0,3),
                 kSpriteReasonSwitchOutputToMask | areaValue, area, id.header(),
                 saveArea,
                 &context0, &context1, &context2, &context3);
}
