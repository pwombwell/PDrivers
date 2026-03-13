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

extern _kernel_oserror* jpeg_ctrans_handle(void* outTableDescriptor,
                                           CoreWS& ws);

static const int32_t kUnitScale[4] = {1, 1, 1, 1};
static const int32_t kIdentityMatrix[6] = {
    0x10000,
    0,
    0,
    0x10000,
    0,
    0
};

static const int32_t* spriteResolveScaleBlock(const int32_t* scale)
{
    if (scale == nullptr || scale == (const int32_t*)(intptr_t)-1)
        return kUnitScale;

    return scale;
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
                                         const int32_t* scale,
                                         int32_t* destCoordsOut)
{
    uint32_t eigMask = (1u << jobWS.screenVars.currxeig) - 1u;
    int32_t right = x + spriteDivideOrIdentity((int32_t)widthPixels * scale[0] *
                                               ((scale[2] & (int32_t)eigMask) == 0 ?
                                                   1 :
                                                   (1 << jobWS.screenVars.currxeig)),
                                               ((scale[2] & (int32_t)eigMask) == 0) ?
                                                   (scale[2] >> jobWS.screenVars.currxeig) :
                                                   scale[2]);

    eigMask = (1u << jobWS.screenVars.curryeig) - 1u;
    int32_t top = y + spriteDivideOrIdentity((int32_t)heightPixels * scale[1] *
                                             ((scale[3] & (int32_t)eigMask) == 0 ?
                                                 1 :
                                                 (1 << jobWS.screenVars.curryeig)),
                                             ((scale[3] & (int32_t)eigMask) == 0) ?
                                                 (scale[3] >> jobWS.screenVars.curryeig) :
                                                 scale[3]);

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

static _kernel_oserror* spriteNormaliseSelector(const Sprite::Selector& sprite,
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
    _kernel_oserror* err = XOS_ReadDynamicArea(3, &systemArea);
    if (err != nullptr)
        return err;

    areaOut = (Sprite::Area*)systemArea;
    nameOrPtrOut = sprite.id().name();
    normalisedReason = (reason & 0xffu) | Sprite::AreaValue_UserName;
    return nullptr;
}

static _kernel_oserror* spritePrepareTranslationTable(const Sprite::Info& spriteInfo,
                                                      uint32_t gcolAction,
                                                      const ColourTrans::Block* requestedTable,
                                                      const ColourTrans::Block*& tableOut,
                                                      uint32_t* temporaryDescriptor,
                                                      JobWS& jobWS,
                                                      CoreWS& ws)
{
    tableOut = requestedTable;
    _kernel_oserror* err = nullptr;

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

static _kernel_oserror* spritePassTransformed(uint32_t reason,
                                              const Sprite::Selector& sprite,
                                              uint32_t flags,
                                              const int32_t* sourceRect,
                                              uint32_t gcolAction,
                                              const int32_t* matrixOrCoords,
                                              const ColourTrans::Block* table,
                                              CoreWS& ws)
{
    uint32_t normalisedReason = 0;
    Sprite::Area* area = nullptr;
    const void* nameOrPtr = nullptr;
    _kernel_oserror* err = spriteNormaliseSelector(sprite,
                                                   reason,
                                                   normalisedReason,
                                                   area,
                                                   nameOrPtr);
    if (err != nullptr)
        return err;

    AutoPassthrough autoPT(ws, Passthrough_Sprite);
    (void)autoPT;
    return _swix(OS_SpriteOp,
                 _INR(0, 7),
                 normalisedReason,
                 area,
                 nameOrPtr,
                 flags,
                 sourceRect,
                 gcolAction,
                 matrixOrCoords,
                 table);
}

static _kernel_oserror* spritePutCommon(uint32_t reason,
                                        const Sprite::Selector& sprite,
                                        int32_t x,
                                        int32_t y,
                                        uint32_t gcolAction,
                                        const int32_t* scale,
                                        const ColourTrans::Block* table,
                                        CoreWS& ws)
{
    if ((ws.currentws->disabled & disabled_nullclip) != 0u)
        return nullptr;

    JobWS& jobWS(toJobWS(*ws.currentws));
    Sprite::Info spriteInfo;
    _kernel_oserror* err = spriteInfo.get(sprite);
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
                                 x,
                                 y,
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

static _kernel_oserror* spriteTransformCommon(uint32_t reason,
                                              const Sprite::Selector& sprite,
                                              uint32_t flags,
                                              const int32_t* sourceRect,
                                              uint32_t gcolAction,
                                              const int32_t* matrixOrCoords,
                                              const ColourTrans::Block* table,
                                              CoreWS& ws)
{
    if ((ws.currentws->disabled & disabled_nullclip) != 0u)
        return nullptr;

    JobWS& jobWS(toJobWS(*ws.currentws));
    Sprite::Info spriteInfo;
    _kernel_oserror* err = spriteInfo.get(sprite);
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

    if ((flags & 1u) != 0u) {
        int32_t adjustedCoords[8];
        for (int i = 0; i < 8; i += 2) {
            adjustedCoords[i] = matrixOrCoords[i];
            adjustedCoords[i + 1] = matrixOrCoords[i + 1];
            spriteOffsetCoords(jobWS, adjustedCoords[i], adjustedCoords[i + 1]);
        }

        return spritePassTransformed(reason,
                                     sprite,
                                     flags,
                                     sourceRect,
                                     gcolAction,
                                     adjustedCoords,
                                     effectiveTable,
                                     ws);
    }

    const int32_t* matrix = matrixOrCoords ? matrixOrCoords : kIdentityMatrix;
    int32_t adjustedMatrix[6];
    adjustedMatrix[0] = XScale(&jobWS, matrix[0]);
    adjustedMatrix[1] = YScale(&jobWS, matrix[1]);
    adjustedMatrix[2] = XScale(&jobWS, matrix[2]);
    adjustedMatrix[3] = YScale(&jobWS, matrix[3]);
    adjustedMatrix[4] = matrix[4];
    adjustedMatrix[5] = matrix[5];
    spriteOffsetCoords(jobWS, adjustedMatrix[4], adjustedMatrix[5]);

    return spritePassTransformed(reason,
                                 sprite,
                                 flags,
                                 sourceRect,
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

_kernel_oserror* sprite_put(uint32_t reason,
                            const Sprite::Selector& sprite,
                            int32_t x,
                            int32_t y,
                            uint32_t gcolAction,
                            const int32_t* scale,
                            const ColourTrans::Block* table,
                            int32_t handle,
                            CoreWS& ws)
{
    (void)handle;
    return spritePutCommon((reason & ~0xffu) | SpriteReason_PutSpriteTransformed,
                           sprite,
                           x,
                           y,
                           gcolAction,
                           scale,
                           table,
                           ws);
}

_kernel_oserror* sprite_mask(uint32_t reason,
                             const Sprite::Selector& sprite,
                             int32_t x,
                             int32_t y,
                             uint32_t gcolAction,
                             const int32_t* scale,
                             const ColourTrans::Block* table,
                             int32_t handle,
                             CoreWS& ws)
{
    (void)table;
    (void)handle;

    uint32_t rgb = 0;
    if (!gcol_lookupbg(disabled_vdu, &rgb, *ws.currentws))
        return nullptr;

    _kernel_oserror* err = setBackgroundColour(rgb, ws);
    if (err != nullptr)
        return err;

    return spritePutCommon((reason & ~0xffu) | SpriteReason_PlotMaskTransformed,
                           sprite,
                           x,
                           y,
                           gcolAction,
                           scale,
                           (const ColourTrans::Block*)(intptr_t)1,
                           ws);
}

_kernel_oserror* sprite_plotmasktransformed(uint32_t reason,
                                            const Sprite::Selector& sprite,
                                            uint32_t flags,
                                            const int32_t* sourceRect,
                                            uint32_t gcolAction,
                                            const int32_t* matrixOrCoords,
                                            const ColourTrans::Block* table,
                                            CoreWS& ws)
{
    return spriteTransformCommon(reason,
                                 sprite,
                                 flags,
                                 sourceRect,
                                 gcolAction,
                                 matrixOrCoords,
                                 table,
                                 ws);
}

_kernel_oserror* sprite_plotspritetransformed(uint32_t reason,
                                              const Sprite::Selector& sprite,
                                              uint32_t flags,
                                              const int32_t* sourceRect,
                                              uint32_t gcolAction,
                                              const int32_t* matrixOrCoords,
                                              const ColourTrans::Block* table,
                                              CoreWS& ws)
{
    return spriteTransformCommon(reason,
                                 sprite,
                                 flags,
                                 sourceRect,
                                 gcolAction,
                                 matrixOrCoords,
                                 table,
                                 ws);
}
