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
static MyError spritePassTransformed(const TransformedSprite& info, JobWS& job)
{
    uint32_t normalisedReason = 0;
    Sprite::Area* area = nullptr;
    const void* nameOrPtr = nullptr;
    MyError err = spriteNormaliseSelector(info.sprite,
                                          info.reason,
                                          normalisedReason,
                                          area,
                                          nameOrPtr);
    if (err != nullptr)
        return err;

    InterceptManager& interceptMgr(CoreWS::instance().interceptMgr());

    ScopedPassthrough scopedPT(interceptMgr, Passthrough_Sprite);

    return _swix(OS_SpriteOp, _INR(0, 7),
                 normalisedReason, area, nameOrPtr, 1,
                 info.sourceRect, info.plotAction, &info.coords, table);
}

// ew.
static void ajustMatrix(JobWS& job, Draw::Matrix& matrix)
{
    matrix.a.fromRaw(XScale(matrix.a.raw(), job));
    matrix.b.fromRaw(YScale(matrix.b.raw(), job));
    matrix.c.fromRaw(XScale(matrix.c.raw(), job));
    matrix.d.fromRaw(YScale(matrix.d.raw(), job));

    matrix.e.fromRaw(XScale(matrix.e.raw(), job));
    matrix.f.fromRaw(XScale(matrix.f.raw(), job));

    matrix.e -= job.output().currentOffset().dx;
    matrix.f -= job.output().currentOffset().dy;
}

static void adjustCoords(JobWS& job, Sprite::Coords& coords)
{
    for (int i = 0; i < 4; ++i) {
        Scale(coords[i], job);

        coords[i] -= job.output().currentOffset();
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

MyError sprite_plottransformed(TransformedSprite& info, CoreJobWS& coreJob)
{
    JobWS& job(toJobWS(coreJob));

    if (!!(job.disabled & Disabled_NullClip))
        return nullptr;

    Sprite::Info spriteInfo;
    MyError err = spriteInfo.get(info.sprite);
    if (err != nullptr)
        return err;

    ColourTrans::Block temporaryDescriptor;
    const ColourTrans::Block* effectiveTable = info.colTable;

    err = spritePrepareTranslationTable(spriteInfo,
                                        info.plotAction,
                                        info.colTable,
                                        effectiveTable,
                                        temporaryDescriptor,
                                        job);
    if (err != nullptr)
        return err;

    if (info.isParallelogram())
        adjustCoords(job, coords);
    else
        adjustMatrix(job, info.matrix);

    return spritePassTransformed(info, job);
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
