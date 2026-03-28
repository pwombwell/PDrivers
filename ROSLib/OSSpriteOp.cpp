#include "OSSpriteOp.h"

#include "../Constants/Sprite.h"

#include "swis.h"

namespace OSSpriteOp {

MyError xcreateSprite(Sprite::AreaValue areaValue, Sprite::Area* area,
                     const char* spriteName, bool createPalette,
                     int width, int height, OS::Mode mode)
{
    return _swix(OS_SpriteOp, _INR(0,6),
                 SpriteReason_CreateSprite | areaValue, area,
                 spriteName, createPalette, width, height, mode.toNumber());
}

MyError xselectSprite(Sprite::AreaValue areaValue,
                     const Sprite::Area* area, Sprite::Id id,
                     Sprite::Header*& header)
{
    return _swix(OS_SpriteOp, _INR(0,2) | _OUT(2),
                 SpriteReason_SelectSprite | areaValue, area, id.header(),
                 &header);
}

MyError xcreateMask(Sprite::AreaValue areaValue, Sprite::Area* area,
                   Sprite::Id id)
{
    return _swix(OS_SpriteOp, _INR(0,2),
                 SpriteReason_CreateMask | areaValue, area, id.header());
}

MyError xputSpriteUserCoords(Sprite::AreaValue areaValue,
                            const Sprite::Area* area, Sprite::Id id,
                            int x, int y, OS::Action action)
{
    return _swix(OS_SpriteOp, _INR(0,5),
                 SpriteReason_PutSpriteUserCoords | areaValue, area, id.header(),
                 x, y, action);
}

MyError xreadPaletteSize(Sprite::AreaValue areaValue,
                        const Sprite::Area* area, Sprite::Id id,
                        int& size, OS::PaletteBase*& palette,
                        OS::Mode& mode)
{
    // OS::Mode is a uint32_t wrapper so this should be fine.
    return _swix(OS_SpriteOp, _INR(0,3) | _OUTR(3,5),
                 SpriteReason_CreateRemovePalette | areaValue, area, id.header(), -1,
                 &size, &palette, &mode);
}

MyError xreadSpriteInfo(Sprite::AreaValue areaValue,
                       const Sprite::Area* area, Sprite::Id id,
                       int& width, int& height, bool& mask,
                       OS::Mode& mode)
{
    return _swix(OS_SpriteOp, _INR(0,2) | _OUTR(3,6),
                 SpriteReason_ReadSpriteSize | areaValue, area, id.header(),
                 &width, &height, &mask, &mode);
}

MyError xreadSaveAreaSize(Sprite::AreaValue areaValue,
                         const Sprite::Area* area, Sprite::Id id,
                         int& saveAreaBytes)
{
    return _swix(OS_SpriteOp, _INR(0,2) | _OUT(2),
                 SpriteReason_ReadSaveAreaSize | areaValue, area, id.header(),
                 &saveAreaBytes);
}

MyError xplotMaskScaled(Sprite::AreaValue areaValue,
                       const Sprite::Area* area, Sprite::Id id,
                       int x, int y, const OS::Factors* factors)
{
    return _swix(OS_SpriteOp, _INR(0,4) | _IN(6),
                 SpriteReason_PlotMaskScaled | areaValue, area, id.header(),
                 x, y, factors);
}

MyError xswitchOutputToSprite(Sprite::AreaValue areaValue,
                             const Sprite::Area* area, Sprite::Id id,
                             Sprite::VDUSaveArea* saveArea, int& context0,
                             int& context1, int& context2,
                             int& context3)
{
    return _swix(OS_SpriteOp, _INR(0,3) | _OUTR(0,3),
                 SpriteReason_SwitchOutputToSprite | areaValue, area, id.header(),
                 saveArea,
                 &context0, &context1, &context2, &context3);
}

MyError xswitchOutputToMask(Sprite::AreaValue areaValue,
                           const Sprite::Area* area, Sprite::Id id,
                           Sprite::VDUSaveArea* saveArea, int& context0,
                           int& context1, int& context2,
                           int& context3)
{
    return _swix(OS_SpriteOp, _INR(0,3) | _OUTR(0,3),
                 SpriteReason_SwitchOutputToMask | areaValue, area, id.header(),
                 saveArea,
                 &context0, &context1, &context2, &context3);
}

MyError xremoveLeftHandWastage(Sprite::AreaValue areaValue,
                              const Sprite::Area* area,
                              Sprite::Id id)
{
    return _swix(OS_SpriteOp, _INR(0,2),
                 SpriteReason_RemoveLeftHandWastage | areaValue, area,
                 id.header());
}

} // namespace OSSpriteOp
