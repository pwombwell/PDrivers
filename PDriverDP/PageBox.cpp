#include "Core/PDriver.h"

#include "Colour.h"
#include "JobWS.h"
#include "PDriverDP.h"
#include "Private.h"

#include "Core/Constants.h"
#include "Core/Intercept.h"
#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

extern const uint32_t SpriteType_New16bpp;
extern const uint32_t SpriteType_New32bpp;

static const uint8_t kColourBackTint[] = {3, 23, 17, 3};

#if Libra1
static const uint8_t kSetSpriteOutputState[] = {
    33,
    26,
    23, 17, 3, 0, 0, 0, 0, 0, 0, 0,
    16,
    5,
    23, 16, 0x41, 0, 0, 0, 0, 0, 0, 0,
#ifdef MonoBufferOK
    23, 17, 4, 1, 0, 0, 0, 0, 0, 0
#endif
};
#else
static const uint8_t kSetSpriteOutputState[] = {
    36,
    26,
    18, 0, 128,
    23, 17, 3, 0, 0, 0, 0, 0, 0, 0,
    16,
    5,
    23, 16, 0x41, 0, 0, 0, 0, 0, 0, 0,
#ifdef MonoBufferOK
    23, 17, 4, 1, 0, 0, 0, 0, 0, 0
#endif
};
#endif

#ifdef MonoBufferOK
#ifdef NbppBufferOK
static const uint8_t kSetBackgroundColourAndEcf[] = {5, 18, 48, 128, 23, 4};

static const uint8_t kFourByFourEcfBytes[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x22, 0x00, 0x00, 0x00, 0x22, 0x00,
    0x88, 0x00, 0x22, 0x00, 0x88, 0x00, 0x22, 0x00,
    0x88, 0x22, 0x22, 0x00, 0x88, 0x22, 0x22, 0x00,
    0x88, 0x22, 0x22, 0x88, 0x88, 0x22, 0x22, 0x88,
    0x88, 0x22, 0x66, 0x88, 0x88, 0x22, 0x66, 0x88,
    0x99, 0x22, 0x66, 0x88, 0x99, 0x22, 0x66, 0x88,
    0x99, 0x22, 0x77, 0x88, 0x99, 0x22, 0x77, 0x88,
    0xDD, 0x22, 0x77, 0x88, 0xDD, 0x22, 0x77, 0x88,
    0xDD, 0x22, 0x77, 0xAA, 0xDD, 0x22, 0x77, 0xAA,
    0xDD, 0xAA, 0x77, 0xAA, 0xDD, 0xAA, 0x77, 0xAA,
    0xDD, 0xEE, 0x77, 0xAA, 0xDD, 0xEE, 0x77, 0xAA,
    0xDD, 0xEE, 0x77, 0xBB, 0xDD, 0xEE, 0x77, 0xBB,
    0xDD, 0xFF, 0x77, 0xBB, 0xDD, 0xFF, 0x77, 0xBB,
    0xDD, 0xFF, 0x77, 0xFF, 0xDD, 0xFF, 0x77, 0xFF,
    0xFF, 0xFF, 0x77, 0xFF, 0xFF, 0xFF, 0x77, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
};

static const uint8_t kEightByEightEcfBytes[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00,
    0x80, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00,
    0x80, 0x00, 0x00, 0x08, 0x08, 0x00, 0x00, 0x00,
    0x80, 0x00, 0x00, 0x08, 0x08, 0x00, 0x00, 0x80,
    0x80, 0x00, 0x00, 0x08, 0x18, 0x00, 0x00, 0x80,
    0x81, 0x00, 0x00, 0x08, 0x18, 0x00, 0x00, 0x80,
    0x81, 0x00, 0x00, 0x08, 0x1C, 0x00, 0x00, 0x80,
    0xC1, 0x00, 0x00, 0x08, 0x1C, 0x00, 0x00, 0x80,
    0xC1, 0x00, 0x00, 0x08, 0x1C, 0x08, 0x00, 0x80,
    0xC1, 0x80, 0x00, 0x08, 0x1C, 0x08, 0x00, 0x80,
    0xC1, 0x80, 0x00, 0x18, 0x1C, 0x08, 0x00, 0x80,
    0xC1, 0x80, 0x00, 0x18, 0x1C, 0x08, 0x00, 0x81,
    0xC1, 0x80, 0x00, 0x1C, 0x1C, 0x08, 0x00, 0x81,
    0xC1, 0x80, 0x00, 0x1C, 0x1C, 0x08, 0x00, 0xC1,
    0xC1, 0x80, 0x00, 0x1C, 0x1C, 0x18, 0x00, 0xC1,
    0xC1, 0x81, 0x00, 0x1C, 0x1C, 0x18, 0x00, 0xC1,
    0xC1, 0x81, 0x00, 0x1C, 0x1C, 0x1C, 0x00, 0xC1,
    0xC1, 0xC1, 0x00, 0x1C, 0x1C, 0x1C, 0x00, 0xC1,
    0xC1, 0xC1, 0x08, 0x1C, 0x1C, 0x1C, 0x00, 0xC1,
    0xC1, 0xC1, 0x08, 0x1C, 0x1C, 0x1C, 0x80, 0xC1,
    0xC1, 0xC1, 0x08, 0x1C, 0x3C, 0x1C, 0x80, 0xC1,
    0xC3, 0xC1, 0x08, 0x1C, 0x3C, 0x1C, 0x80, 0xC1,
    0xC3, 0xC1, 0x08, 0x1C, 0x3E, 0x1C, 0x80, 0xC1,
    0xE3, 0xC1, 0x08, 0x1C, 0x3E, 0x1C, 0x80, 0xC1,
    0xE3, 0xC1, 0x08, 0x1C, 0x3E, 0x1C, 0x88, 0xC1,
    0xE3, 0xC1, 0x88, 0x1C, 0x3E, 0x1C, 0x88, 0xC1,
    0xE3, 0xC1, 0x98, 0x1C, 0x3E, 0x1C, 0x88, 0xC1,
    0xE3, 0xC1, 0x98, 0x1C, 0x3E, 0x1C, 0x89, 0xC1,
    0xE3, 0xC1, 0x9C, 0x1C, 0x3E, 0x1C, 0x89, 0xC1,
    0xE3, 0xC1, 0x9C, 0x1C, 0x3E, 0x1C, 0xC9, 0xC1,
    0xE3, 0xC1, 0x9C, 0x3C, 0x3E, 0x1C, 0xC9, 0xC1,
    0xE3, 0xC1, 0x9C, 0x3C, 0x3E, 0x1C, 0xC9, 0xC3,
    0xE3, 0xC1, 0x9C, 0x3E, 0x3E, 0x1C, 0xC9, 0xC3,
    0xE3, 0xC1, 0x9C, 0x3E, 0x3E, 0x1C, 0xC9, 0xE3,
    0xE3, 0xC1, 0x9C, 0x3E, 0x3E, 0x3C, 0xC9, 0xE3,
    0xE3, 0xC3, 0x9C, 0x3E, 0x3E, 0x3C, 0xC9, 0xE3,
    0xE3, 0xC3, 0x9C, 0x3E, 0x3E, 0x3E, 0xC9, 0xE3,
    0xE3, 0xE3, 0x9C, 0x3E, 0x3E, 0x3E, 0xC9, 0xE3,
    0xE3, 0xE3, 0x9C, 0x3E, 0x3E, 0x3E, 0xD9, 0xE3,
    0xE3, 0xE3, 0x9D, 0x3E, 0x3E, 0x3E, 0xD9, 0xE3,
    0xE3, 0xE3, 0x9D, 0x3E, 0x3E, 0x3E, 0xDD, 0xE3,
    0xE3, 0xE3, 0xDD, 0x3E, 0x3E, 0x3E, 0xDD, 0xE3,
    0xE3, 0xE3, 0xFD, 0x3E, 0x3E, 0x3E, 0xDD, 0xE3,
    0xE3, 0xE3, 0xFD, 0x3E, 0x3E, 0x3E, 0xDF, 0xE3,
    0xE3, 0xE3, 0xFF, 0x3E, 0x3E, 0x3E, 0xDF, 0xE3,
    0xE3, 0xE3, 0xFF, 0x3E, 0x3E, 0x3E, 0xFF, 0xE3,
    0xE3, 0xEB, 0xFF, 0x3E, 0x3E, 0x3E, 0xFF, 0xE3,
    0xE3, 0xEB, 0xFF, 0x3E, 0x3E, 0xBE, 0xFF, 0xE3,
    0xE3, 0xEB, 0xFF, 0x3E, 0x7E, 0xBE, 0xFF, 0xE3,
    0xE7, 0xEB, 0xFF, 0x3E, 0x7E, 0xBE, 0xFF, 0xE3,
    0xE7, 0xEB, 0xFF, 0x3E, 0x7F, 0xBE, 0xFF, 0xE3,
    0xF7, 0xEB, 0xFF, 0x3E, 0x7F, 0xBE, 0xFF, 0xE3,
    0xF7, 0xEB, 0xFF, 0x3E, 0x7F, 0xBE, 0xFF, 0xEB,
    0xF7, 0xEB, 0xFF, 0xBE, 0x7F, 0xBE, 0xFF, 0xEB,
    0xF7, 0xFB, 0xFF, 0xBE, 0x7F, 0xBE, 0xFF, 0xEB,
    0xF7, 0xFB, 0xFF, 0xBE, 0x7F, 0xBF, 0xFF, 0xEB,
    0xF7, 0xFF, 0xFF, 0xBE, 0x7F, 0xBF, 0xFF, 0xEB,
    0xF7, 0xFF, 0xFF, 0xBE, 0x7F, 0xFF, 0xFF, 0xEB,
    0xF7, 0xFF, 0xFF, 0xFE, 0x7F, 0xFF, 0xFF, 0xEB,
    0xF7, 0xFF, 0xFF, 0xFE, 0x7F, 0xFF, 0xFF, 0xEF,
    0xF7, 0xFF, 0xFF, 0xFF, 0x7F, 0xFF, 0xFF, 0xEF,
    0xF7, 0xFF, 0xFF, 0xFF, 0x7F, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0x7F, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
};
#endif
#endif

static _kernel_oserror* setBackgroundColour(uint32_t bbGGRR00, CoreWS& ws)
{
    JobWS& jobWS(toJobWS(*ws.currentws));
    (void)jobWS;

#ifdef Libra1
    if (jobWS.config().stripType() == 4 || jobWS.config().stripType() == 5)
        return XOS_SetColour(16, colour_rgbto256colpixval(bbGGRR00, ws));
#endif

#ifdef MonoBufferOK
    uint32_t pixval = colour_rgbto256colpixval(bbGGRR00, ws);

#ifdef NbppBufferOK
    if (jobWS.config().outputBpp() != 8)
    {
        const uint8_t* table = nullptr;
        uint32_t index = 0;

        if (jobWS.output().halftoneX() == 4) {
            table = kFourByFourEcfBytes;
#ifdef PDumperColours
            index = (pixval >> 8) & 0xFFu;
#else
            index = pixval & 0xFFu;
#endif
        } else {
            table = kEightByEightEcfBytes;
#ifdef PDumperColours
            index = (pixval >> 16) & 0xFFu;
#else
            index = pixval & 0xFFu;
#endif
        }

        const uint8_t* entry = table + (index * 8u);
        _kernel_oserror* err = vdu_counted_string(ws, kSetBackgroundColourAndEcf);
        if (err != nullptr)
            return err;

        uint32_t word0 = (uint32_t)entry[0] | ((uint32_t)entry[1] << 8) |
                         ((uint32_t)entry[2] << 16) | ((uint32_t)entry[3] << 24);
        uint32_t word1 = (uint32_t)entry[4] | ((uint32_t)entry[5] << 8) |
                         ((uint32_t)entry[6] << 16) | ((uint32_t)entry[7] << 24);

        err = vdu_pair(ws, word0 & 0xFFFFu);
        if (err != nullptr)
            return err;
        err = vdu_pair(ws, word0 >> 16);
        if (err != nullptr)
            return err;
        err = vdu_pair(ws, word1 & 0xFFFFu);
        if (err != nullptr)
            return err;
        return vdu_pair(ws, word1 >> 16);
    }
#endif
#else
    uint32_t pixval = colour_rgbtopixval(bbGGRR00, ws);
#endif

#ifdef Libra1
    return XOS_SetColour(16, pixval);
#else
    uint32_t gcol = (pixval & 0x87u) |
                    ((pixval & 0x70u) >> 1) |
                    ((pixval & 0x08u) << 3);

    _kernel_oserror* err = vdu_pair(ws, 18);
    if (err != nullptr)
        return err;
    err = vdu_char(ws, (uint8_t)((gcol >> 2) | 0x80u));
    if (err != nullptr)
        return err;
    err = vdu_counted_string(ws, kColourBackTint);
    if (err != nullptr)
        return err;
    err = vdu_char(ws, (uint8_t)((gcol << 6) & 0xFFu));
    if (err != nullptr)
        return err;
    err = vdu_pair(ws, 0);
    if (err != nullptr)
        return err;
    err = vdu_pair(ws, 0);
    if (err != nullptr)
        return err;
    return vdu_pair(ws, 0);
#endif
}

static uint32_t calculatePixelMemory(uint32_t lineLength, uint32_t stripRows,
                                     const JobWS& jobWS)
{
    uint32_t pixelBytes = lineLength;

#ifdef MonoBufferOK
#ifdef NbppBufferOK
    if (jobWS.config().outputBpp() != 8) {
        pixelBytes += 7;
        pixelBytes >>= 3;
    }
#endif
#endif

    pixelBytes += 3;
    pixelBytes &= ~3u;
    pixelBytes *= stripRows;

#if Libra1
    if (jobWS.config().stripType() == 4)
        pixelBytes <<= 1;
    else if (jobWS.config().stripType() == 5)
        pixelBytes <<= 2;
#endif

    return pixelBytes;
}

static uint32_t outputBufferCount(const JobWS& jobWS)
{
#if MultiplePasses
    uint32_t count = jobWS.config().noPasses();
    if (count == 0)
        count = 1;
    if (jobWS.config().stripType() == 3)
        count += 1;
    return count;
#else
    (void)jobWS;
    return 1;
#endif
}

static uint32_t spritePaletteBytes(const JobWS& jobWS)
{
#if Libra1
    if (jobWS.config().stripType() == 4 || jobWS.config().stripType() == 5)
        return 0;
#endif

    return 8u << jobWS.config().outputBpp();
}

static OS::Mode outputBufferMode(const JobWS& jobWS)
{
#if Libra1
    if (jobWS.config().stripType() == 4 || jobWS.config().stripType() == 5) {
        uint32_t modeWord;
        if (jobWS.config().stripType() == 4)
            modeWord = SpriteType_New16bpp << 27;
        else
            modeWord = SpriteType_New32bpp << 27;

        modeWord |= 90u << 14;
        modeWord |= 90u << 1;
        modeWord |= 1;
        return OS::Mode(modeWord);
    }
#endif

#ifdef MonoBufferOK
#ifdef NbppBufferOK
    return OS::Mode(jobWS.config().outputBpp() == 8 ? 21 : 18);
#else
    return OS::Mode(jobWS.config().use1bpp() == 0 ? 21 : 18);
#endif
#else
    return OS::Mode(21);
#endif
}

static uint32_t currentStripRows(const JobWS& jobWS)
{
    return jobWS.output().clipHeight() >> bufferpix_l2size;
}

static void setBufferName(DpBufferSprite& buffer, uint32_t index)
{
    char* name = buffer.nameBuffer();
    for (uint32_t i = 0; i < 12; ++i)
        name[i] = '0';
    name[12] = '\0';

    uint32_t pos = 12;
    do {
        --pos;
        name[pos] = (char)('0' + (index % 10));
        index /= 10;
    } while (index != 0 && pos > 0);
}

static _kernel_oserror* deleteBufferSprite(JobWS& jobWS,
                                           DpBufferSprite& buffer,
                                           CoreWS& ws)
{
    if (!buffer.hasName())
        return nullptr;

    AutoPassthrough autoPT(ws, Passthrough_Sprite);
    _kernel_oserror* err = Sprite::xdeleteSprite(buffer.selector(jobWS.output().spriteArea()));
    buffer.reset();
    return err;
}

static _kernel_oserror* releaseBufferState(JobWS& jobWS, CoreWS& ws)
{
    _kernel_oserror* firstErr = restore_output_state(&jobWS, ws);

    for (uint32_t i = 0; i < max_passes + 2; ++i) {
        _kernel_oserror* err = deleteBufferSprite(jobWS, jobWS.output().lineBuffer(i), ws);
        if (firstErr == nullptr && err != nullptr)
            firstErr = err;
    }

    {
        _kernel_oserror* err = deleteBufferSprite(jobWS, jobWS.output().rotationBuffer(), ws);
        if (firstErr == nullptr && err != nullptr)
            firstErr = err;
    }

    jobWS.output().currentBuffer() = nullptr;

    if (jobWS.output().vduSaveArea() != nullptr) {
        _kernel_oserror* err = rma_free(jobWS.output().vduSaveArea());
        if (firstErr == nullptr && err != nullptr)
            firstErr = err;
        jobWS.output().vduSaveArea() = nullptr;
    }

    if (jobWS.output().ownsSpriteAreaAllocation()) {
        _kernel_oserror* err = rma_free(jobWS.output().spriteArea());
        if (firstErr == nullptr && err != nullptr)
            firstErr = err;
    }

    jobWS.output().markSpriteAreaUnavailable();
    jobWS.output().savedVduState().unset();
    jobWS.output().setBufferMarked(false);
    return firstErr;
}

static _kernel_oserror* createBufferSprite(JobWS& jobWS,
                                           DpBufferSprite& buffer,
                                           uint32_t index,
                                           uint32_t widthPixels,
                                           uint32_t heightPixels,
                                           CoreWS& ws)
{
    setBufferName(buffer, index);

    AutoPassthrough autoPT(ws, Passthrough_Sprite);
    return Sprite::xcreateSprite(buffer.selector(jobWS.output().spriteArea()),
                                 spritePaletteBytes(jobWS) != 0,
                                 (int)widthPixels,
                                 (int)heightPixels,
                                 outputBufferMode(jobWS));
}

static _kernel_oserror* prepareCurrentBuffer(JobWS& jobWS, CoreWS& ws)
{
    _kernel_oserror* err = redirect_output(&jobWS, ws);
    if (err != nullptr)
        return err;

#if Libra1
    err = setBackgroundColour(0xffffff00u, ws);
    if (err != nullptr)
        return err;
#endif

    err = vdu_counted_string(ws, kSetSpriteOutputState);
    if (err != nullptr)
        return err;

    ws.currentws->disabled |= disabled_nullclip;
    jobWS.output().setBufferMarked(false);
    return nullptr;
}

static uint32_t scaledMpToPixels(int32_t valueMp, uint32_t dpi)
{
    if (valueMp <= 0 || dpi == 0u)
        return 0;

    int32_t product = valueMp * (int32_t)dpi;
    return (uint32_t)Divide(product, 72000);
}

static bool rectTransformState(const UserRectangle& rect,
                               uint8_t& rotationId,
                               int32_t& xScale,
                               int32_t& yScale)
{
    int32_t xx = rect.recttransform[0];
    int32_t yx = rect.recttransform[1];
    int32_t xy = rect.recttransform[2];
    int32_t yy = rect.recttransform[3];

    bool diagonalZero = (xx == 0 && yy == 0);
    bool offDiagonalZero = (yx == 0 && xy == 0);
    if (diagonalZero == offDiagonalZero)
        return false;

    if (diagonalZero) {
        if (yx == 0 || xy == 0)
            return false;

        rotationId = 1u;
        xScale = yx;
        yScale = -xy;
    } else {
        if (xx == 0 || yy == 0)
            return false;

        rotationId = 0u;
        xScale = xx;
        yScale = yy;
    }

    if (xScale < 0) {
        rotationId |= 2u;
        xScale = -xScale;
    }
    if (yScale < 0) {
        rotationId |= 4u;
        yScale = -yScale;
    }

    return true;
}

static _kernel_oserror* computePrintArea(const CoreJobWS& jobWS,
                                         int32_t area[4],
                                         CoreWS& ws)
{
    area[0] = 0x7FFFFFFF;
    area[1] = 0x7FFFFFFF;
    area[2] = (int32_t)0x80000000u;
    area[3] = (int32_t)0x80000000u;

    for (UserRectangle* rect = jobWS.rectlist.head(); rect != nullptr; rect = rect->next()) {
        uint8_t rotationId = 0;
        int32_t xScale = 0;
        int32_t yScale = 0;
        if (!rectTransformState(*rect, rotationId, xScale, yScale))
            return LookupSingle(ws, ErrorBlock_PrintBadTransform);

        update_limits(area, rect->rectbottomleft[0], rect->rectbottomleft[1]);

        int32_t transformedX = 0;
        int32_t transformedY = 0;
        transform_point(rect->recttransform,
                        rect->rectbox[0],
                        rect->rectbox[1],
                        &transformedX,
                        &transformedY);
        update_limits(area,
                      rect->rectbottomleft[0] + transformedX,
                      rect->rectbottomleft[1] + transformedY);
    }

    if (area[0] > area[2] || area[1] > area[3]) {
        area[0] = (int32_t)jobWS.pageSize.leftX;
        area[1] = (int32_t)jobWS.pageSize.bottomY;
        area[2] = (int32_t)jobWS.pageSize.leftX;
        area[3] = (int32_t)jobWS.pageSize.bottomY;
        return nullptr;
    }

    if (area[0] < (int32_t)jobWS.pageSize.leftX)
        area[0] = (int32_t)jobWS.pageSize.leftX;
    if (area[1] < (int32_t)jobWS.pageSize.bottomY)
        area[1] = (int32_t)jobWS.pageSize.bottomY;
    if (area[2] > (int32_t)jobWS.pageSize.rightX)
        area[2] = (int32_t)jobWS.pageSize.rightX;
    if (area[3] > (int32_t)jobWS.pageSize.topY)
        area[3] = (int32_t)jobWS.pageSize.topY;

    return nullptr;
}

static void initialiseCurrentRectangle(CoreJobWS& coreJobWS, JobWS& jobWS)
{
    jobWS.output().currentRectRef() = coreJobWS.rectlist.head();
}

static _kernel_oserror* startPage(int32_t copies, JobWS& jobWS, CoreWS& ws)
{
    PDumperCall call = {0};
    call.r0 = (uint32_t)copies;
    call.r1 = jobWS.jobhandle;
    call.r2 = jobWS.config().stripType();
    call.r3 = jobWS.output().topMargin();
    call.r4 = (uint32_t)(uintptr_t)&jobWS.config().pdumperWord();
    call.r5 = (uint32_t)(uintptr_t)jobWS.config().configBytes();
    call.r6 = jobWS.config().leftMargin();
    call.r7 = jobWS.info.pixelResX | (jobWS.info.pixelResY << 16);

    _kernel_oserror* err = CallPDumperForJob(&jobWS, ws, PDumperReason_StartPage, &call);
    if (err == nullptr)
        jobWS.output().setCurrentLine(-(int32_t)jobWS.output().topMargin());

    return err;
}

static _kernel_oserror* endPage(int32_t copiesIn,
                                int32_t* copiesOut,
                                JobWS& jobWS,
                                CoreWS& ws)
{
    PDumperCall call = {0};
    call.r0 = (uint32_t)copiesIn;
    call.r1 = jobWS.jobhandle;
    call.r2 = jobWS.config().stripType();
    call.r3 = (uint32_t)(uintptr_t)&jobWS.config().pdumperWord();
    call.r4 = (uint32_t)(uintptr_t)jobWS.config().configBytes();

    _kernel_oserror* err = CallPDumperForJob(&jobWS, ws, PDumperReason_EndPage, &call);
    if (err != nullptr)
        return err;

    *copiesOut = copiesIn - 1;
    return nullptr;
}

static _kernel_oserror* configurePrintAreaMetrics(CoreJobWS& coreJobWS,
                                                  JobWS& jobWS,
                                                  CoreWS& ws)
{
    _kernel_oserror* err = computePrintArea(coreJobWS, jobWS.output().printAreaWords(), ws);
    if (err != nullptr)
        return err;

    const int32_t* printArea = jobWS.output().printAreaWords();
    int32_t heightMp = printArea[3] - printArea[1];
    int32_t topBlankMp = (int32_t)coreJobWS.pageSize.topY - printArea[3];
    int32_t leftBlankMp = printArea[0] - (int32_t)coreJobWS.pageSize.leftX;
    int32_t widthMp = printArea[2] - printArea[0];

    if (heightMp <= 0 || widthMp <= 0)
        return LookupSingle(ws, ErrorBlock_PrintRectanglesMiss);

    jobWS.output().setTotalHeight(scaledMpToPixels(heightMp, coreJobWS.info.pixelResY));
    jobWS.output().setTopMargin(scaledMpToPixels(topBlankMp, coreJobWS.info.pixelResY));
    jobWS.config().setLeftMargin(scaledMpToPixels(leftBlankMp, coreJobWS.info.pixelResX));
    jobWS.output().setLineLength(scaledMpToPixels(widthMp, coreJobWS.info.pixelResX));
    return nullptr;
}

static _kernel_oserror* pageboxMemorySetup(int32_t copies,
                                           CoreJobWS& coreJobWS,
                                           JobWS& jobWS,
                                           CoreWS& ws)
{
    _kernel_oserror* err = releaseBufferState(jobWS, ws);
    if (err != nullptr)
        return err;

    uint32_t stripRows = jobWS.config().dumpDepth();
    if (stripRows == 0)
        stripRows = 1;

    uint32_t lineLength = jobWS.output().lineLength();
    uint32_t pixelBytes = calculatePixelMemory(lineLength, stripRows, jobWS);
    uint32_t spriteAreaBytes = sizeof(Sprite::Area) +
                               sizeof(Sprite::Header) +
                               spritePaletteBytes(jobWS) +
                               pixelBytes;

    void* block = nullptr;
    err = rma_claim(spriteAreaBytes, block);
    if (err != nullptr)
        return err;

    Sprite::Area* area = (Sprite::Area*)block;
    area->view().initialiseCheekily(spriteAreaBytes);
    jobWS.output().spriteAreaRef() = area;
    jobWS.output().setSprHeadSize(sizeof(Sprite::Header) + spritePaletteBytes(jobWS));
    jobWS.output().setSprBlockSize(sizeof(Sprite::Area) + jobWS.output().sprHeadSize());

    jobWS.output().lineBuffer(0).reset();
    jobWS.output().rotationBuffer().reset();
    jobWS.output().currentBuffer() = &jobWS.output().lineBuffer(0);

    err = createBufferSprite(jobWS, jobWS.output().lineBuffer(0), 0,
                             lineLength, stripRows, ws);
    if (err != nullptr) {
        (void)releaseBufferState(jobWS, ws);
        return err;
    }

    jobWS.output().setClipSize(lineLength << bufferpix_l2size,
                               stripRows << bufferpix_l2size);

    int saveAreaBytes = 0;
    {
        AutoPassthrough autoPT(ws, Passthrough_Sprite);
        err = Sprite::xreadSaveAreaSize(jobWS.output().lineBuffer(0).selector(area),
                                        saveAreaBytes);
    }
    if (err != nullptr) {
        (void)releaseBufferState(jobWS, ws);
        return err;
    }

    if (saveAreaBytes <= 0) {
        (void)releaseBufferState(jobWS, ws);
        return LookupSingle(ws, ErrorBlock_PrintNoFreeMemory);
    }

    void* saveBlock = nullptr;
    err = rma_claim((size_t)saveAreaBytes, saveBlock);
    if (err != nullptr) {
        (void)releaseBufferState(jobWS, ws);
        return err;
    }

    jobWS.output().vduSaveArea() = (Sprite::VDUSaveArea*)saveBlock;
    jobWS.output().vduSaveArea()->initialise();

    initialiseCurrentRectangle(coreJobWS, jobWS);

    err = prepareCurrentBuffer(jobWS, ws);
    if (err != nullptr) {
        (void)releaseBufferState(jobWS, ws);
        return err;
    }

    err = startPage(copies, jobWS, ws);
    if (err != nullptr)
        (void)releaseBufferState(jobWS, ws);
    return err;
}

static _kernel_oserror* dumpOneChunk(JobWS& jobWS,
                                     uint8_t* pixelData,
                                     int32_t& rowsRemaining,
                                     uint32_t rowBytes,
                                     int32_t& rowsDumped,
                                     CoreWS& ws)
{
    int32_t chunkRows = jobWS.config().dumpDepth();
    while (chunkRows < 32)
        chunkRows <<= 1;

    int32_t rowsToDump = rowsRemaining;
    if (rowsToDump > chunkRows)
        rowsToDump = chunkRows;

    PDumperCall call = {0};
    call.r0 = (uint32_t)(uintptr_t)pixelData;
    call.r1 = jobWS.jobhandle;
    call.r2 = jobWS.config().stripType();
    call.r3 = jobWS.output().lineLength();
    call.r4 = (uint32_t)rowsToDump;
    call.r5 = rowBytes;
    call.r6 = jobWS.output().halftoneWord();
    call.r7 = (uint32_t)(uintptr_t)jobWS.config().configBytes();
    call.r8 = (uint32_t)(uintptr_t)&jobWS.config().pdumperWord();

    _kernel_oserror* err = CallPDumperForJob(&jobWS, ws, PDumperReason_OutputDump, &call);
    if (err != nullptr)
        return err;

    rowsRemaining -= rowsToDump;
    rowsDumped = rowsToDump;
    return nullptr;
}

static _kernel_oserror* dumpCurrentBuffer(JobWS& jobWS, CoreWS& ws)
{
    _kernel_oserror* err = restore_output_state(&jobWS, ws);
    if (err != nullptr)
        return err;

    Sprite::ResolvedSelector resolved;
    {
        AutoPassthrough autoPT(ws, Passthrough_Sprite);
        err = jobWS.output().lineBuffer(0).selector(jobWS.output().spriteArea()).resolve(resolved);
        if (err != nullptr)
            return err;

        err = Sprite::xremoveLeftHandWastage(resolved);
        if (err != nullptr)
            return err;
    }

    Sprite::HeaderView header(*resolved.header());
    uint8_t* pixelData = header.imagePtr();
    uint32_t bufferRows = header.height() ;
    int32_t rowsRemaining = (int32_t)jobWS.output().totalHeight() -
                            (int32_t)jobWS.output().currentLine();
    if (rowsRemaining > (int32_t)bufferRows)
        rowsRemaining = (int32_t)bufferRows;
    if (rowsRemaining < 0)
        rowsRemaining = 0;

    uint32_t rowBytes = (uint32_t)header.rowBytes();
    while (rowsRemaining > 0) {
        int32_t rowsDumped = 0;
        err = dumpOneChunk(jobWS, pixelData, rowsRemaining, rowBytes, rowsDumped, ws);
        if (err != nullptr)
            return err;

        if (rowsRemaining > 0)
            pixelData += rowBytes * rowsDumped;
    }

    return nullptr;
}

static int32_t scaledOriginOffset(int32_t coordMp, int32_t scaledFactor)
{
    int32_t lo = 0;
    int32_t hi = 0;
    full_signed_multiply(coordMp << bufferpix_l2size, scaledFactor, &lo, &hi);

    int32_t quotient = 0;
    uint32_t remainder = 0;
    extended_divide(hi, lo, 72000 * 256, &quotient, &remainder);
    return quotient;
}

static bool prepareRectangle(const UserRectangle& rect,
                             JobWS& jobWS,
                             CoreJobWS& coreJobWS,
                             int32_t& leftOut,
                             int32_t& bottomOut,
                             int32_t& rightOut,
                             int32_t& topOut)
{
    uint8_t rotationId = 0;
    int32_t xScaleFactor = 0;
    int32_t yScaleFactor = 0;
    if (!rectTransformState(rect, rotationId, xScaleFactor, yScaleFactor))
        return false;

    const int32_t* printArea = jobWS.output().printAreaWords();
    int32_t stripTopPixels = (int32_t)jobWS.output().totalHeight() -
                             (int32_t)jobWS.output().currentLine();
    int32_t stripBottomPixels = stripTopPixels - (int32_t)currentStripRows(jobWS);

    int32_t top = Divide(stripTopPixels * 72000, (int32_t)coreJobWS.info.pixelResY) + printArea[1];
    int32_t bottom = Divide(stripBottomPixels * 72000, (int32_t)coreJobWS.info.pixelResY) + printArea[1];
    int32_t left = printArea[0] - rect.rectbottomleft[0];
    int32_t right = printArea[2] - rect.rectbottomleft[0];
    bottom -= rect.rectbottomleft[1];
    top -= rect.rectbottomleft[1];

    if ((rotationId & 1u) != 0u) {
        int32_t rotatedLeft = bottom;
        int32_t rotatedBottom = -left;
        int32_t rotatedRight = top;
        int32_t rotatedTop = -right;
        left = rotatedLeft;
        bottom = rotatedBottom;
        right = rotatedRight;
        top = rotatedTop;
    }

    int32_t transformedLeft = 0;
    int32_t transformedRight = 0;
    int32_t transformedBottom = 0;
    int32_t transformedTop = 0;

    divide_and_scale(left, xScaleFactor, &transformedLeft);
    divide_and_scale(right, xScaleFactor, &transformedRight);
    divide_and_scale(bottom, yScaleFactor, &transformedBottom);
    divide_and_scale(top, yScaleFactor, &transformedTop);

    if ((rotationId & 2u) != 0u) {
        transformedLeft = -transformedLeft;
        transformedRight = -transformedRight;
    }
    if ((rotationId & 4u) != 0u) {
        transformedBottom = -transformedBottom;
        transformedTop = -transformedTop;
    }

    int32_t originXMp = ((rotationId & 2u) != 0u) ? transformedRight : transformedLeft;
    bool useBottomForOriginY = (((rotationId >> 2) & 1u) == (rotationId & 1u));
    int32_t originYMp = useBottomForOriginY ? transformedBottom : transformedTop;

    if (transformedLeft > transformedRight) {
        int32_t temp = transformedLeft;
        transformedLeft = transformedRight;
        transformedRight = temp;
    }
    if (transformedBottom > transformedTop) {
        int32_t temp = transformedBottom;
        transformedBottom = transformedTop;
        transformedTop = temp;
    }

    int32_t rectWidthMp = rect.rectbox[0] * 400;
    int32_t rectHeightMp = rect.rectbox[1] * 400;
    if (transformedRight < 0 || transformedTop < 0)
        return false;
    if (transformedLeft > rectWidthMp || transformedBottom > rectHeightMp)
        return false;

    leftOut = Divide(transformedLeft, 400) - 2;
    bottomOut = Divide(transformedBottom, 400) - 2;
    rightOut = Divide(transformedRight, 400) + 2;
    topOut = Divide(transformedTop, 400) + 2;

    int32_t xDpi = (rotationId & 1u) ? (int32_t)coreJobWS.info.pixelResY
                                     : (int32_t)coreJobWS.info.pixelResX;
    int32_t yDpi = (rotationId & 1u) ? (int32_t)coreJobWS.info.pixelResX
                                     : (int32_t)coreJobWS.info.pixelResY;
    int32_t currentXScale = xScaleFactor * xDpi;
    int32_t currentYScale = yScaleFactor * yDpi;

    jobWS.output().setRotationId(rotationId);
    jobWS.output().setCurrentScale(currentXScale, currentYScale);
    jobWS.output().setCurrentOffset(scaledOriginOffset(originXMp, currentXScale),
                                    scaledOriginOffset(originYMp, currentYScale));

    coreJobWS.usersbg = rect.rectanglebg;
    coreJobWS.usersoffset[0] = rect.rectoffset[0];
    coreJobWS.usersoffset[1] = rect.rectoffset[1];
    coreJobWS.usersbox[0] = rect.rectbox[0];
    coreJobWS.usersbox[1] = rect.rectbox[1];
    coreJobWS.userstransform[0] = rect.recttransform[0];
    coreJobWS.userstransform[1] = rect.recttransform[1];
    coreJobWS.userstransform[2] = rect.recttransform[2];
    coreJobWS.userstransform[3] = rect.recttransform[3];
    coreJobWS.usersbottomleft[0] = rect.rectbottomleft[0];
    coreJobWS.usersbottomleft[1] = rect.rectbottomleft[1];

    return true;
}

_kernel_oserror* pagebox_setup(int32_t copies,
                               uint32_t page_sequence,
                               const char* page_number,
                               CoreWS& ws)
{
    (void)page_sequence;
    (void)page_number;

    CoreJobWS& coreJobWS(*ws.currentws);
    JobWS& jobWS(toJobWS(coreJobWS));

    ws.jpeg_maxmemory = 0u;

    _kernel_oserror* err = configurePrintAreaMetrics(coreJobWS, jobWS, ws);
    if (err != nullptr)
        return err;

    if (ws.counting_pass != 0u) {
        ws.counting_nextrect = coreJobWS.rectlist.head();
        return nullptr;
    }

    return pageboxMemorySetup(copies, coreJobWS, jobWS, ws);
}

_kernel_oserror* pagebox_nextbox(int32_t copies_in,
                                 int32_t* copies_out,
                                 uint32_t* rect_id_out,
                                 int32_t* left_out,
                                 int32_t* bottom_out,
                                 int32_t* right_out,
                                 int32_t* top_out,
                                 CoreWS& ws)
{
    CoreJobWS& coreJobWS(*ws.currentws);
    JobWS& jobWS(toJobWS(coreJobWS));

    if (ws.counting_pass != 0u) {
        UserRectangle* rect = ws.counting_nextrect;
        if (rect != nullptr) {
            ws.counting_nextrect = rect->next();

            if (copies_out != nullptr)
                *copies_out = copies_in;
            if (rect_id_out != nullptr)
                *rect_id_out = rect->rectangleid;
            if (left_out != nullptr)
                *left_out = rect->rectoffset[0];
            if (bottom_out != nullptr)
                *bottom_out = rect->rectoffset[1];
            if (right_out != nullptr)
                *right_out = rect->rectoffset[0] + rect->rectbox[0];
            if (top_out != nullptr)
                *top_out = rect->rectoffset[1] + rect->rectbox[1];
            return nullptr;
        }

        ws.counting_pass = 0u;
        _kernel_oserror* err = pageboxMemorySetup(copies_in, coreJobWS, jobWS, ws);
        if (err != nullptr)
            return err;
    }

    UserRectangle* rect = jobWS.output().currentRect();
    int32_t left = 0;
    int32_t bottom = 0;
    int32_t right = 0;
    int32_t top = 0;
    for (;;) {
        while (rect != nullptr) {
            jobWS.output().currentRectRef() = rect->next();

            if (prepareRectangle(*rect,
                                 jobWS,
                                 coreJobWS,
                                 left,
                                 bottom,
                                 right,
                                 top)) {
                _kernel_oserror* err = pagebox_setmaxbox(ws);
                if (err != nullptr)
                    return err;

                if (copies_out != nullptr)
                    *copies_out = copies_in;
                if (rect_id_out != nullptr)
                    *rect_id_out = rect->rectangleid;
                if (left_out != nullptr)
                    *left_out = left;
                if (bottom_out != nullptr)
                    *bottom_out = bottom;
                if (right_out != nullptr)
                    *right_out = right;
                if (top_out != nullptr)
                    *top_out = top;
                jobWS.output().setBufferMarked(true);
                return nullptr;
            }

            rect = jobWS.output().currentRect();
        }

        _kernel_oserror* err = dumpCurrentBuffer(jobWS, ws);
        if (err != nullptr)
            return err;

        err = prepareCurrentBuffer(jobWS, ws);
        if (err != nullptr)
            return err;

        jobWS.output().setCurrentLine((int32_t)jobWS.output().currentLine() +
                                      (int32_t)currentStripRows(jobWS));

        if (jobWS.output().currentLine() < jobWS.output().totalHeight()) {
            initialiseCurrentRectangle(coreJobWS, jobWS);
            rect = jobWS.output().currentRect();
            continue;
        }

        int32_t nextCopies = 0;
        err = endPage(copies_in, &nextCopies, jobWS, ws);
        if (err != nullptr)
            return err;

        if (nextCopies == 0) {
            if (copies_out != nullptr)
                *copies_out = 0;
            return nullptr;
        }

        copies_in = nextCopies;
        err = pageboxMemorySetup(copies_in, coreJobWS, jobWS, ws);
        if (err != nullptr)
            return err;

        initialiseCurrentRectangle(coreJobWS, jobWS);
        rect = jobWS.output().currentRect();
    }
}

_kernel_oserror* pagebox_setmaxbox(CoreWS& ws)
{
    CoreJobWS& jobWS(*ws.currentws);

    return pagebox_setnewbox(0,
                             0,
                             jobWS.usersbox[0],
                             jobWS.usersbox[1],
                             ws);
}

_kernel_oserror* pagebox_setnewbox(int32_t left,
                                   int32_t bottom,
                                   int32_t right,
                                   int32_t top,
                                   CoreWS& ws)
{
    JobWS& jobWS(toJobWS(*ws.currentws));

    left = (XScale(&jobWS, left << 8) - (int32_t)jobWS.output().currentXOffset()) >> 8;
    right = (XScale(&jobWS, right << 8) - (int32_t)jobWS.output().currentXOffset()) >> 8;
    bottom = (YScale(&jobWS, bottom << 8) - (int32_t)jobWS.output().currentYOffset()) >> 8;
    top = (YScale(&jobWS, top << 8) - (int32_t)jobWS.output().currentYOffset()) >> 8;

    left &= ~((int32_t)bufferpix_mask);
    bottom &= ~((int32_t)bufferpix_mask);
    right &= ~((int32_t)bufferpix_mask);
    top &= ~((int32_t)bufferpix_mask);

    if (left > right) {
        int32_t t = left;
        left = right;
        right = t;
    }
    if (bottom > top) {
        int32_t t = bottom;
        bottom = top;
        top = t;
    }

    if (right < 0 || top < 0 ||
        left > (int32_t)jobWS.output().clipWidth() ||
        bottom > (int32_t)jobWS.output().clipHeight()) {
        ws.currentws->disabled |= disabled_nullclip;
        return nullptr;
    }

    ws.currentws->disabled &= ~disabled_nullclip;

    if (left < 0)
        left = 0;
    if (bottom < 0)
        bottom = 0;
    if (right > (int32_t)jobWS.output().clipWidth())
        right = (int32_t)jobWS.output().clipWidth();
    if (top > (int32_t)jobWS.output().clipHeight())
        top = (int32_t)jobWS.output().clipHeight();

    right -= 1;
    top -= 1;

    _kernel_oserror* err = vdu_char(ws, 24);
    if (err != nullptr)
        return err;
    err = vdu_pair(ws, (uint32_t)left);
    if (err != nullptr)
        return err;
    err = vdu_pair(ws, (uint32_t)bottom);
    if (err != nullptr)
        return err;
    err = vdu_pair(ws, (uint32_t)right);
    if (err != nullptr)
        return err;
    return vdu_pair(ws, (uint32_t)top);
}

_kernel_oserror* pagebox_cleartobg(CoreWS& ws)
{
    if ((ws.currentws->disabled & disabled_nullclip) != 0u)
        return nullptr;

    _kernel_oserror* err = setBackgroundColour((uint32_t)ws.currentws->usersbg, ws);
    if (err != nullptr)
        return err;

    return vdu_char(ws, 16);
}
