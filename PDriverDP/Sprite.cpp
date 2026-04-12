#include "kernel.h"
#include "Core/PDriver.h"

#include "Colour.h"
#include "JobWS.h"
#include "PDriverDP.h"
#include "Private.h"

#include "Common/ColTrans.h"

#include "Core/Colour.h"
#include "Core/Constants.h"
#include "Core/Intercept.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include "RLib/Constants/Sprite.h"

#include <swis.h>

extern MyError jpeg_ctrans_handle(void* outTableDescriptor,
                                           CoreWS& ws);

static const Sprite::ScaleFactor kUnitScale = {1, 1, 1, 1};

enum SpriteTransformType {
    SpriteTransform_Matrix,
    SpriteTransform_Coords
};

static Sprite::ScaleFactor spriteResolveScaleBlock(const Sprite::ScaleFactor* scale)
{
    if (scale == nullptr || scale == (const Sprite::ScaleFactor*)(intptr_t)-1)
        return kUnitScale;

    return *scale;
}

static bool spriteHasTranslationTable(const ColourTrans::Block* table)
{
    return !(table == nullptr || table == (const ColourTrans::Block*)(intptr_t)-1);
}

static void spriteScaleCoords(JobWS& jobWS,
                              int32_t& x,
                              int32_t& y)
{
    x = (XScale(&jobWS, x << 8) - (int32_t)jobWS.output().currentXOffset()) >> 8;
    y = (YScale(&jobWS, y << 8) - (int32_t)jobWS.output().currentYOffset()) >> 8;
}

static void spriteOffsetCoords(JobWS& jobWS,
                               int32_t& x,
                               int32_t& y)
{
    x = XScale(&jobWS, x) - (int32_t)jobWS.output().currentXOffset();
    y = YScale(&jobWS, y) - (int32_t)jobWS.output().currentYOffset();
}

static int32_t spriteDivideOrIdentity(int32_t dividend,
                                      int32_t divisor)
{
    if (divisor == 0)
        return dividend;

    return Divide(dividend, divisor);
}

static void spriteBuildScaledDestination(JobWS& jobWS,
                                         uint32_t widthPixels,
                                         uint32_t heightPixels,
                                         int32_t x,
                                         int32_t y,
                                         const Sprite::ScaleFactor& scale,
                                         int32_t* destCoordsOut)
{
    uint32_t eigMask = (1u << jobWS.screenVars.currxeig) - 1u;
    int32_t right = x + spriteDivideOrIdentity((int32_t)widthPixels *
                                               (int32_t)scale.multiplierX *
                                               (((int32_t)scale.divisorX & (int32_t)eigMask) == 0 ?
                                                   1 :
                                                   (1 << jobWS.screenVars.currxeig)),
                                               (((int32_t)scale.divisorX & (int32_t)eigMask) == 0) ?
                                                   ((int32_t)scale.divisorX >> jobWS.screenVars.currxeig) :
                                                   (int32_t)scale.divisorX);

    eigMask = (1u << jobWS.screenVars.curryeig) - 1u;
    int32_t top = y + spriteDivideOrIdentity((int32_t)heightPixels *
                                             (int32_t)scale.multiplierY *
                                             (((int32_t)scale.divisorY & (int32_t)eigMask) == 0 ?
                                                 1 :
                                                 (1 << jobWS.screenVars.curryeig)),
                                             (((int32_t)scale.divisorY & (int32_t)eigMask) == 0) ?
                                                 ((int32_t)scale.divisorY >> jobWS.screenVars.curryeig) :
                                                 (int32_t)scale.divisorY);

    spriteScaleCoords(jobWS, right, top);
    right >>= bufferpix_l2size;
    right <<= (8 + bufferpix_l2size);
    top >>= bufferpix_l2size;
    top <<= (8 + bufferpix_l2size);

    destCoordsOut[2] = right;
    destCoordsOut[4] = right;
    destCoordsOut[1] = top;
    destCoordsOut[3] = top;

    spriteScaleCoords(jobWS, x, y);
    x >>= bufferpix_l2size;
    x <<= (8 + bufferpix_l2size);
    y >>= bufferpix_l2size;
    y <<= (8 + bufferpix_l2size);

    destCoordsOut[0] = x;
    destCoordsOut[6] = x;
    destCoordsOut[7] = y;
    destCoordsOut[5] = y;
}

static MyError spriteNormaliseSelector(const Sprite::Selector& sprite,
                                                uint32_t reason,
                                                uint32_t& normalisedReason,
                                                Sprite::Area*& areaOut,
                                                const void*& nameOrPtrOut)
{
    normalisedReason = reason;
    areaOut = sprite.area().ptr();
    if (sprite.areaValue() == Sprite::AreaValue_UserPtr)
        nameOrPtrOut = sprite.id().header();
    else
        nameOrPtrOut = sprite.id().name();

    if (sprite.areaValue() != Sprite::AreaValue_System)
        return nullptr;

    void* systemArea = nullptr;
    MyError err = XOS_ReadDynamicArea(3, &systemArea);
    if (err != nullptr)
        return err;

    areaOut = (Sprite::Area*)systemArea;
    nameOrPtrOut = sprite.id().name();
    normalisedReason = (reason & 0xffu) | Sprite::AreaValue_UserName;
    return nullptr;
}

static MyError spritePrepareTranslationTable(const Sprite::Info& spriteInfo,
                                                      uint32_t gcolAction,
                                                      const ColourTrans::Block* requestedTable,
                                                      const ColourTrans::Block*& tableOut,
                                                      uint32_t* temporaryDescriptor,
                                                      JobWS& jobWS,
                                                      CoreWS& ws)
{
    tableOut = requestedTable;
    MyError err = nullptr;

#if Medusa
    uint32_t log2bpp = 0;
    err = OS::xreadModeVariable(spriteInfo.mode(),
                                OS::ModeVar_Log2BPP,
                                log2bpp);
    if (err != nullptr)
        return err;

    if ((log2bpp == 4u || log2bpp == 5u) && jobWS.config().stripType() <= 2u) {
        err = jpeg_ctrans_handle(temporaryDescriptor, ws);
        if (err != nullptr)
            return err;
        tableOut = (const ColourTrans::Block*)(const void*)temporaryDescriptor;
    }
#endif

    if (spriteHasTranslationTable(tableOut))
        return nullptr;

    void* temporaryTable = jobWS.plot().dashPatternBytes();
    err = _swix(ColourTrans_SelectTable,
                _INR(0, 5),
                -1,
                -1,
                -1,
                -1,
                temporaryTable,
                gcolAction);
    if (err != nullptr)
        return err;

    tableOut = (const ColourTrans::Block*)temporaryTable;
    return nullptr;
}

static MyError spritePassTransformed(uint32_t reason,
                                              const Sprite::Selector& sprite,
                                              uint32_t flags,
                                              const int32_t* sourceRect,
                                              uint32_t gcolAction,
                                              const int32_t* transform,
                                              const ColourTrans::Block* table,
                                              CoreWS& ws)
{
    uint32_t normalisedReason = 0;
    Sprite::Area* area = nullptr;
    const void* nameOrPtr = nullptr;
    MyError err = spriteNormaliseSelector(sprite,
                                                   reason,
                                                   normalisedReason,
                                                   area,
                                                   nameOrPtr);
    if (err != nullptr)
        return err;

    AutoPassthrough autoPT(ws.m_interceptor, Passthrough_Sprite);
    (void)autoPT;
    return _swix(OS_SpriteOp,
                 _INR(0, 7),
                 normalisedReason,
                 area,
                 nameOrPtr,
                 flags,
                 sourceRect,
                 gcolAction,
                 transform,
                 table);
}

static const int32_t* spriteRawSourceRect(const Rect<OS::Unit>* sourceRect,
                                          int32_t* raw)
{
    if (sourceRect == nullptr)
        return nullptr;

    raw[0] = sourceRect->x0.raw();
    raw[1] = sourceRect->y0.raw();
    raw[2] = sourceRect->x1.raw();
    raw[3] = sourceRect->y1.raw();
    return raw;
}

static void spriteBuildAdjustedMatrix(JobWS& jobWS,
                                      const Draw::Matrix& matrix,
                                      int32_t* adjustedMatrix)
{
    adjustedMatrix[0] = XScale(&jobWS, matrix.a.raw());
    adjustedMatrix[1] = YScale(&jobWS, matrix.b.raw());
    adjustedMatrix[2] = XScale(&jobWS, matrix.c.raw());
    adjustedMatrix[3] = YScale(&jobWS, matrix.d.raw());
    adjustedMatrix[4] = matrix.e.raw();
    adjustedMatrix[5] = matrix.f.raw();
    spriteOffsetCoords(jobWS, adjustedMatrix[4], adjustedMatrix[5]);
}

static void spriteBuildAdjustedCoords(JobWS& jobWS,
                                      const Sprite::Coords& coords,
                                      int32_t* adjustedCoords)
{
    for (int i = 0; i < 4; ++i) {
        adjustedCoords[i * 2] = coords[i].x.raw();
        adjustedCoords[i * 2 + 1] = coords[i].y.raw();
        spriteOffsetCoords(jobWS,
                           adjustedCoords[i * 2],
                           adjustedCoords[i * 2 + 1]);
    }
}

static MyError spritePutCommon(uint32_t reason,
                                        const Sprite::Selector& sprite,
                                        const Point<OS::Unit>& point,
                                        uint32_t gcolAction,
                                        const Sprite::ScaleFactor* scale,
                                        const ColourTrans::Block* table,
                                        CoreWS& ws)
{
    if ((ws.currentws->disabled & Disabled_NullClip) != 0u)
        return nullptr;

    JobWS& jobWS(toJobWS(*ws.currentws));
    Sprite::Info spriteInfo;
    MyError err = spriteInfo.get(sprite);
    if (err != nullptr)
        return err;

    uint32_t temporaryDescriptor[3];
    const ColourTrans::Block* effectiveTable = table;
    err = spritePrepareTranslationTable(spriteInfo,
                                        gcolAction,
                                        table,
                                        effectiveTable,
                                        temporaryDescriptor,
                                        jobWS,
                                        ws);
    if (err != nullptr)
        return err;

    int32_t* destCoords = (int32_t*)jobWS.plot().spriteScaleWords();
    spriteBuildScaledDestination(jobWS,
                                 spriteInfo.width(),
                                 spriteInfo.height(),
                                 point.x.raw(),
                                 point.y.raw(),
                                 spriteResolveScaleBlock(scale),
                                 destCoords);

    return spritePassTransformed(reason,
                                 sprite,
                                 1u,
                                 nullptr,
                                 gcolAction,
                                 destCoords,
                                 effectiveTable,
                                 ws);
}

static MyError spriteTransformCommon(uint32_t reason,
                                              const Sprite::Selector& sprite,
                                              uint32_t flags,
                                              const Rect<OS::Unit>* sourceRect,
                                              uint32_t gcolAction,
                                              SpriteTransformType transformType,
                                              const Draw::Matrix* matrix,
                                              const Sprite::Coords* coords,
                                              const ColourTrans::Block* table,
                                              CoreWS& ws)
{
    if ((ws.currentws->disabled & Disabled_NullClip) != 0u)
        return nullptr;

    JobWS& jobWS(toJobWS(*ws.currentws));
    Sprite::Info spriteInfo;
    MyError err = spriteInfo.get(sprite);
    if (err != nullptr)
        return err;

    uint32_t temporaryDescriptor[3];
    const ColourTrans::Block* effectiveTable = table;
    err = spritePrepareTranslationTable(spriteInfo,
                                        gcolAction,
                                        table,
                                        effectiveTable,
                                        temporaryDescriptor,
                                        jobWS,
                                        ws);
    if (err != nullptr)
        return err;

    int32_t rawSource[4];
    const int32_t* rawSourceRect = spriteRawSourceRect(sourceRect, rawSource);

    if (transformType == SpriteTransform_Coords) {
        int32_t adjustedCoords[8];
        spriteBuildAdjustedCoords(jobWS, *coords, adjustedCoords);

        return spritePassTransformed(reason,
                                     sprite,
                                     flags,
                                     rawSourceRect,
                                     gcolAction,
                                     adjustedCoords,
                                     effectiveTable,
                                     ws);
    }

    int32_t adjustedMatrix[6];
    spriteBuildAdjustedMatrix(jobWS, *matrix, adjustedMatrix);

    return spritePassTransformed(reason,
                                 sprite,
                                 flags,
                                 rawSourceRect,
                                 gcolAction,
                                 adjustedMatrix,
                                 effectiveTable,
                                 ws);
}

void sprite_clear32Ktable(JobWS& jobWS)
{
    jobWS.colourTrans32K.init();
    jobWS.colourTrans32K_4 = 0;
}

void sprite_free32Ktable(JobWS& jobWS)
{
    (void)jobWS.colourTrans32K.free();
    jobWS.colourTrans32K_4 = 0;
}

MyError sprite_put(uint32_t reason,
                   const Sprite::Selector& sprite,
                   const Point<OS::Unit>& point,
                   OS::GCOLAction gcolAction,
                   const Sprite::ScaleFactor* scale,
                   const ColourTrans::Block* table,
                   CoreWS& ws)
{
    return spritePutCommon((reason & ~0xffu) | SpriteReason_PutSpriteTransformed,
                           sprite,
                           point,
                           gcolAction,
                           scale,
                           table,
                           ws);
}

MyError sprite_mask(uint32_t reason,
                    const Sprite::Selector& sprite,
                    const Point<OS::Unit>& point,
                    const Sprite::ScaleFactor* scale,
                    CoreWS& ws)
{
    uint32_t rgb = 0;
    if (!gcol_lookupbg(Disabled_VDU, &rgb, *ws.currentws))
        return nullptr;

    MyError err = setBackgroundColour(rgb, ws);
    if (err != nullptr)
        return err;

    return spritePutCommon((reason & ~0xffu) | SpriteReason_PlotMaskTransformed,
                           sprite,
                           point,
                           OS::GCOLAction_Src,
                           scale,
                           (const ColourTrans::Block*)(intptr_t)1,
                           ws);
}

MyError sprite_plotmasktransformed(uint32_t reason,
                                   const Sprite::Selector& sprite,
                                   uint32_t flags,
                                   const Rect<OS::Unit>* sourceRect,
                                   uint32_t gcolAction,
                                   const Draw::Matrix& matrix,
                                   CoreWS& ws)
{
    if (sourceRect == nullptr)
        flags &= ~(1u << 1);

    return spriteTransformCommon(reason, sprite, flags & ~1u,
                                 sourceRect,
                                 gcolAction, SpriteTransform_Matrix,
                                 &matrix, nullptr,
                                 (const ColourTrans::Block*)(intptr_t)1, ws);
}

MyError sprite_plotmasktransformed(uint32_t reason,
                                   const Sprite::Selector& sprite,
                                   uint32_t flags,
                                   const Rect<OS::Unit>* sourceRect,
                                   uint32_t gcolAction,
                                   const Sprite::Coords& coords,
                                   CoreWS& ws)
{
    if (sourceRect == nullptr)
        flags &= ~(1u << 1);

    return spriteTransformCommon(reason, sprite, flags | 1u,
                                 sourceRect,
                                 gcolAction, SpriteTransform_Coords,
                                 nullptr, &coords,
                                 (const ColourTrans::Block*)(intptr_t)1, ws);
}

MyError sprite_plotspritetransformed(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     uint32_t flags,
                                     const Rect<OS::Unit>* sourceRect,
                                     uint32_t gcolAction,
                                     const Draw::Matrix& matrix,
                                     const ColourTrans::Block* table,
                                     CoreWS& ws)
{
    if (sourceRect == nullptr)
        flags &= ~(1u << 1);

    return spriteTransformCommon(reason, sprite, flags & ~1u,
                                 sourceRect,
                                 gcolAction, SpriteTransform_Matrix,
                                 &matrix, nullptr, table, ws);
}

MyError sprite_plotspritetransformed(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     uint32_t flags,
                                     const Rect<OS::Unit>* sourceRect,
                                     uint32_t gcolAction,
                                     const Sprite::Coords& coords,
                                     const ColourTrans::Block* table,
                                     CoreWS& ws)
{
    if (sourceRect == nullptr)
        flags &= ~(1u << 1);

    return spriteTransformCommon(reason, sprite, flags | 1u,
                                 sourceRect,
                                 gcolAction, SpriteTransform_Coords,
                                 nullptr, &coords, table, ws);
}
