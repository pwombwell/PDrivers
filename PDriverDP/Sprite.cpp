#include "kernel.h"
#include "Core/PDriver.h"

#include "Colour.h"
#include "JobWS.h"
#include "PDriverDP.h"
#include "Private.h"

#include "Common/ColTrans.h"

#include "Core/Colour.h"
#include "Core/Constants.h"
#include "Core/InterceptManager.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include "RLib/Constants/Sprite.h"

#include <swis.h>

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

static void spriteScaleCoords(JobWS& job,
                              int32_t& x,
                              int32_t& y)
{
    x = (XScale(x << 8, job) - (int32_t)job.output().currentOffset().dx.raw()) >> 8;
    y = (YScale(y << 8, job) - (int32_t)job.output().currentOffset().dy.raw()) >> 8;
}

static void spriteOffsetCoords(JobWS& job,
                               int32_t& x,
                               int32_t& y)
{
    x = XScale(x, job) - (int32_t)job.output().currentOffset().dx.raw();
    y = YScale(y, job) - (int32_t)job.output().currentOffset().dy.raw();
}

static int32_t spriteDivideOrIdentity(int32_t dividend,
                                      int32_t divisor)
{
    if (divisor == 0)
        return dividend;

    return Divide(dividend, divisor);
}



static void spriteBuildScaledDestination(JobWS& job,
                                         uint32_t widthPixels,
                                         uint32_t heightPixels,
                                         int32_t x,
                                         int32_t y,
                                         const Sprite::ScaleFactor& scale,
                                         Sprite::Coords& destCoords)
{
    uint32_t eigMask = (1u << job.screenVars.currxeig) - 1u;

    int32_t right = x + spriteDivideOrIdentity((int32_t)widthPixels *
                                               (int32_t)scale.multiplierX *
                                               (((int32_t)scale.divisorX & (int32_t)eigMask) == 0 ?
                                                   1 :
                                                   (1 << job.screenVars.currxeig)),
                                               (((int32_t)scale.divisorX & (int32_t)eigMask) == 0) ?
                                                   ((int32_t)scale.divisorX >> job.screenVars.currxeig) :
                                                   (int32_t)scale.divisorX);

    eigMask = (1u << job.screenVars.curryeig) - 1u;
    int32_t top = y + spriteDivideOrIdentity((int32_t)heightPixels *
                                             (int32_t)scale.multiplierY *
                                             (((int32_t)scale.divisorY & (int32_t)eigMask) == 0 ?
                                                 1 :
                                                 (1 << job.screenVars.curryeig)),
                                             (((int32_t)scale.divisorY & (int32_t)eigMask) == 0) ?
                                                 ((int32_t)scale.divisorY >> job.screenVars.curryeig) :
                                                 (int32_t)scale.divisorY);

    spriteScaleCoords(job, right, top);
    right >>= bufferpix_l2size;
    Draw::Unit unitRight = Draw::Unit::fromRaw(right << bufferpix_l2size);

    top >>= bufferpix_l2size;
    Draw::Unit unitTop = Draw::Unit::fromRaw(top << bufferpix_l2size);


    spriteScaleCoords(job, x, y);
    x >>= bufferpix_l2size;
    Draw::Unit unitX = Draw::Unit::fromRaw(x << bufferpix_l2size);

    y >>= bufferpix_l2size;
    Draw::Unit unitY = Draw::Unit::fromRaw(y << bufferpix_l2size);

    destCoords[0] = Point<Draw::Unit>(unitX,     unitTop);
    destCoords[0] = Point<Draw::Unit>(unitRight, unitTop);
    destCoords[0] = Point<Draw::Unit>(unitRight, unitY);
    destCoords[0] = Point<Draw::Unit>(unitX,     unitY);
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
                                             Sprite::PlotAction plotAction,
                                             const ColourTrans::Block* requestedTable,
                                             const ColourTrans::Block*& tableOut,
                                             ColourTrans::Block& temporaryDescriptor,
                                             JobWS& job)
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

    if ((log2bpp == 4u || log2bpp == 5u) && job.config().stripType() <= 2u) {
        if ((err = jpeg_ctrans_handle(temporaryDescriptor, job)) != nullptr)
            return err;
        tableOut = &temporaryDescriptor;
    }
#endif

    if (spriteHasTranslationTable(tableOut))
        return nullptr;

    ColourTrans::Block* temporaryTable = &job.spriteWS().colourTransBlock();
    err = _swix(ColourTrans_SelectTable,
                _INR(0, 5),
                -1,
                -1,
                -1,
                -1,
                temporaryTable,
                plotAction);
    if (err != nullptr)
        return err;

    tableOut = temporaryTable;
    return nullptr;
}

static MyError spritePassTransformed(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     uint32_t flags,
                                     const int32_t* sourceRect,
                                     Sprite::PlotAction plotAction,
                                     const int32_t* transform,
                                     const ColourTrans::Block* table,
                                     JobWS& job)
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

    InterceptManager& interceptMgr(CoreWS::instance().interceptMgr());

    ScopedPassthrough scopedPT(interceptMgr, Passthrough_Sprite);
    (void)scopedPT;

    return _swix(OS_SpriteOp, _INR(0, 7),
                 normalisedReason, area, nameOrPtr, flags,
                 sourceRect, plotAction, transform, table);
}

// FIXME: Duplicates the above for type-safety of parallogram. Have a think!
static MyError spritePassTransformed(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     const int32_t* sourceRect,
                                     Sprite::PlotAction plotAction,
                                     const Sprite::Coords& parallelogram,
                                     const ColourTrans::Block* table,
                                     JobWS& job)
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

    InterceptManager& interceptMgr(CoreWS::instance().interceptMgr());

    ScopedPassthrough scopedPT(interceptMgr, Passthrough_Sprite);

    return _swix(OS_SpriteOp, _INR(0, 7),
                 normalisedReason, area, nameOrPtr, 1,
                 sourceRect, plotAction, &parallelogram, table);
}


static const int32_t* spriteRawSourceRect(const Rect<OS::Unit>* sourceRect, int32_t* raw)
{
    if (sourceRect == nullptr)
        return nullptr;

    raw[0] = sourceRect->x0.raw();
    raw[1] = sourceRect->y0.raw();
    raw[2] = sourceRect->x1.raw();
    raw[3] = sourceRect->y1.raw();
    return raw;
}

static void spriteBuildAdjustedMatrix(JobWS& job,
                                      const Draw::Matrix& matrix,
                                      int32_t* adjustedMatrix)
{
    adjustedMatrix[0] = XScale(matrix.a.raw(), job);
    adjustedMatrix[1] = YScale(matrix.b.raw(), job);
    adjustedMatrix[2] = XScale(matrix.c.raw(), job);
    adjustedMatrix[3] = YScale(matrix.d.raw(), job);
    adjustedMatrix[4] = matrix.e.raw();
    adjustedMatrix[5] = matrix.f.raw();
    spriteOffsetCoords(job, adjustedMatrix[4], adjustedMatrix[5]);
}

static void spriteBuildAdjustedCoords(JobWS& job,
                                      const Sprite::Coords& coords,
                                      int32_t* adjustedCoords)
{
    for (int i = 0; i < 4; ++i) {
        adjustedCoords[i * 2] = coords[i].x.raw();
        adjustedCoords[i * 2 + 1] = coords[i].y.raw();
        spriteOffsetCoords(job,
                           adjustedCoords[i * 2],
                           adjustedCoords[i * 2 + 1]);
    }
}

static MyError spritePutCommon(uint32_t reason,
                               const Sprite::Selector& sprite,
                               const Point<OS::Unit>& point,
                               Sprite::PlotAction plotAction,
                               const Sprite::ScaleFactor* scale,
                               const ColourTrans::Block* table,
                               JobWS& job)
{
    if ((job.disabled & Disabled_NullClip) != 0)
        return nullptr;

    Sprite::Info spriteInfo;
    MyError err = spriteInfo.get(sprite);
    if (err != nullptr)
        return err;

    ColourTrans::Block temporaryDescriptor;
    const ColourTrans::Block* effectiveTable = table;
    err = spritePrepareTranslationTable(spriteInfo,
                                        plotAction,
                                        table,
                                        effectiveTable,
                                        temporaryDescriptor,
                                        job);
    if (err != nullptr)
        return err;

    Sprite::Coords parallelogram;
    spriteBuildScaledDestination(job,
                                 spriteInfo.width(),
                                 spriteInfo.height(),
                                 point.x.raw(),
                                 point.y.raw(),
                                 spriteResolveScaleBlock(scale),
                                 parallelogram);

    return spritePassTransformed(reason,
                                 sprite,
                                 nullptr,
                                 plotAction,
                                 parallelogram,
                                 effectiveTable,
                                 job);
}

static MyError spriteTransformCommon(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     uint32_t flags,
                                     const Rect<OS::Unit>* sourceRect,
                                     Sprite::PlotAction plotAction,
                                     SpriteTransformType transformType,
                                     const Draw::Matrix* matrix,
                                     const Sprite::Coords* coords,
                                     const ColourTrans::Block* table,
                                     JobWS& job)
{
    if ((job.disabled & Disabled_NullClip) != 0u)
        return nullptr;

    Sprite::Info spriteInfo;
    MyError err = spriteInfo.get(sprite);
    if (err != nullptr)
        return err;

    ColourTrans::Block temporaryDescriptor;
    const ColourTrans::Block* effectiveTable = table;
    err = spritePrepareTranslationTable(spriteInfo,
                                        plotAction,
                                        table,
                                        effectiveTable,
                                        temporaryDescriptor,
                                        job);
    if (err != nullptr)
        return err;

    int32_t rawSource[4];
    const int32_t* rawSourceRect = spriteRawSourceRect(sourceRect, rawSource);

    if (transformType == SpriteTransform_Coords) {
        int32_t adjustedCoords[8];
        spriteBuildAdjustedCoords(job, *coords, adjustedCoords);

        return spritePassTransformed(reason,
                                     sprite,
                                     flags,
                                     rawSourceRect,
                                     plotAction,
                                     adjustedCoords,
                                     effectiveTable,
                                     job);
    }

    int32_t adjustedMatrix[6];
    spriteBuildAdjustedMatrix(job, *matrix, adjustedMatrix);

    return spritePassTransformed(reason,
                                 sprite,
                                 flags,
                                 rawSourceRect,
                                 plotAction,
                                 adjustedMatrix,
                                 effectiveTable,
                                 job);
}

void sprite_clear32Ktable(JobWS& job)
{
    job.colourTrans32K.init();
    job.colourTrans32K_4 = StripType_Monochrome;
}

void sprite_free32Ktable(JobWS& job)
{
    (void)job.colourTrans32K.free();
    job.colourTrans32K_4 = StripType_Monochrome;
}

MyError sprite_put(uint32_t reason,
                   const Sprite::Selector& sprite,
                   const Point<OS::Unit>& point,
                   Sprite::PlotAction plotAction,
                   const Sprite::ScaleFactor* scale,
                   const ColourTrans::Block* table,
                   CoreJobWS& coreJob)
{
    return spritePutCommon((reason & ~0xffu) | SpriteReason_PutSpriteTransformed,
                           sprite,
                           point,
                           plotAction,
                           scale,
                           table,
                           toJobWS(coreJob));
}

MyError sprite_mask(uint32_t reason,
                    const Sprite::Selector& sprite,
                    const Point<OS::Unit>& point,
                    const Sprite::ScaleFactor* scale,
                    CoreJobWS& coreJob)
{
    JobWS& job(toJobWS(coreJob));

    uint32_t rgb = 0;
    if (!gcol_lookupbg(Disabled_VDU, &rgb, job))
        return nullptr;

    MyError err = setBackgroundColour(rgb, job);
    if (err != nullptr)
        return err;

    return spritePutCommon((reason & ~0xffu) | SpriteReason_PlotMaskTransformed,
                           sprite,
                           point,
                           Sprite::PlotAction(OS::GCOLAction_Src),
                           scale,
                           (const ColourTrans::Block*)(intptr_t)1,
                           toJobWS(coreJob));
}

MyError sprite_plotmasktransformed(uint32_t reason,
                                   const Sprite::Selector& sprite,
                                   uint32_t flags,
                                   const Rect<OS::Unit>* sourceRect,
                                   Sprite::PlotAction plotAction,
                                   const Draw::Matrix& matrix,
                                   CoreJobWS& coreJob)
{
    if (sourceRect == nullptr)
        flags &= ~(1u << 1);

    return spriteTransformCommon(reason, sprite, flags & ~1u,
                                 sourceRect,
                                 plotAction, SpriteTransform_Matrix,
                                 &matrix, nullptr,
                                 (const ColourTrans::Block*)(intptr_t)1,
                                 toJobWS(coreJob));
}

MyError sprite_plotmasktransformed(uint32_t reason,
                                   const Sprite::Selector& sprite,
                                   uint32_t flags,
                                   const Rect<OS::Unit>* sourceRect,
                                   Sprite::PlotAction plotAction,
                                   const Sprite::Coords& coords,
                                   CoreJobWS& coreJob)
{
    if (sourceRect == nullptr)
        flags &= ~(1u << 1);

    return spriteTransformCommon(reason, sprite, flags | 1u,
                                 sourceRect,
                                 plotAction, SpriteTransform_Coords,
                                 nullptr, &coords,
                                 (const ColourTrans::Block*)(intptr_t)1,
                                 toJobWS(coreJob));
}

MyError sprite_plotspritetransformed(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     uint32_t flags,
                                     const Rect<OS::Unit>* sourceRect,
                                     Sprite::PlotAction plotAction,
                                     const Draw::Matrix& matrix,
                                     const ColourTrans::Block* table,
                                     CoreJobWS& coreJob)
{
    if (sourceRect == nullptr)
        flags &= ~(1u << 1);

    return spriteTransformCommon(reason, sprite, flags & ~1u,
                                 sourceRect,
                                 plotAction, SpriteTransform_Matrix,
                                 &matrix, nullptr, table, toJobWS(coreJob));
}

MyError sprite_plotspritetransformed(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     uint32_t flags,
                                     const Rect<OS::Unit>* sourceRect,
                                     Sprite::PlotAction plotAction,
                                     const Sprite::Coords& coords,
                                     const ColourTrans::Block* table,
                                     CoreJobWS& coreJob)
{
    if (sourceRect == nullptr)
        flags &= ~(1u << 1);

    return spriteTransformCommon(reason, sprite, flags | 1u,
                                 sourceRect,
                                 plotAction, SpriteTransform_Coords,
                                 nullptr, &coords, table, toJobWS(coreJob));
}
