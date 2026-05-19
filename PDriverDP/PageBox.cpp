#include "Core/PDriver.h"

#include "Colour.h"
#include "JobWS.h"
#include "PDriverDP.h"
#include "Private.h"

#include "Core/Constants.h"
#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

extern const uint32_t SpriteType_New16bpp;
extern const uint32_t SpriteType_New32bpp;

static const uint8_t setbcolourandECF[] = {5, 18, 64, 0, 23, 5};
static const uint8_t colour_backtint[] = {3, 23, 17, 3};
static const char kPDriverDPMaxMemName[] = "PDriverDP$MaxMem";

enum {
    kMaxSystemSpriteAreaBytes = 4 * 1024 * 1024,
    kMinWimpLeaveBytes = 32 * 1024,
    kMinRmaLeaveBytes = 4 * 1024
};

// 33/36 = vdu_counted_string_size Libra1 vs not Libra1
// `set_sprite_output_state`
static const uint8_t kSetSpriteOutputState[] = {
    26,                         // full sprite
#if Libra1
    // Get rid of VDU 18 to stop black border see set_sprite_background
#else
    18, 0, 128,
#endif
    23,17,3,0, 0,0,0,0,0,0,     // full white background
    16,                         // CLG
    5,                          // set VDU 5 mode
    23,16,0x41,0, 0,0,0,0,0,0,  // cursor actions
#ifdef MonoBufferOK
    23,17,4,1, 0,0,0,0,0,0      // Archie mode ECFs
#endif
};

// `setbackground_colour`
MyError setBackgroundColour(uint32_t bbGGRR00, JobWS& job)
{
#ifdef Libra1
    if (job.config().stripType() == 4 || job.config().stripType() == 5) {
        uint32_t pixval = 0;
        MyError err = colour_rgbto256colpixval(bbGGRR00, pixval, job);
        if (err != nullptr)
            return err;
        return XOS_SetColour(16, pixval); // set bit 4 - alter background
    }
#endif

#ifdef MonoBufferOK
    uint32_t pixval = 0;
    MyError err = colour_rgbto256colpixval(bbGGRR00, pixval, job);
    if (err != nullptr)
        return err;

#ifdef NbppBufferOK
    bool useECF = job.config().outputBpp() != 8; // `job_output_bpp`
#else
    bool useECF = job.config().job_use_1bpp() != 8; // `job_use_1bpp`
#endif
    if (useECF) {
        const uint8_t* table = nullptr;
        uint32_t index = pixval;

        if (job.output().halftoneX() == 4) {
            table = fourbyfourECFbytes;
#ifdef PDumperColours
            index = (pixval >> 8) & 0xFFu;
#endif
        } else {
            table = eightbyeightECFbytes;
#ifdef PDumperColours
            index = (pixval >> 16) & 0xFFu;
#endif
        }

        const uint8_t* entry = table + (index * 8u);
        err = vdu_counted_string(setbcolourandECF);
        if (err != nullptr)
            return err;

        uint32_t word0 = (uint32_t)entry[0] | ((uint32_t)entry[1] << 8) |
                         ((uint32_t)entry[2] << 16) | ((uint32_t)entry[3] << 24);
        uint32_t word1 = (uint32_t)entry[4] | ((uint32_t)entry[5] << 8) |
                         ((uint32_t)entry[6] << 16) | ((uint32_t)entry[7] << 24);

        err = vdu_pair(word0 & 0xFFFFu);
        if (err != nullptr)
            return err;
        err = vdu_pair(word0 >> 16);
        if (err != nullptr)
            return err;
        err = vdu_pair(word1 & 0xFFFFu);
        if (err != nullptr)
            return err;
        return vdu_pair(word1 >> 16);
    }
#else
    uint32_t pixval = colour_rgbtopixval(bbGGRR00, ws);
#endif

#ifdef Libra1
    return XOS_SetColour(16, pixval); // set bit 4 - alter background
#else
    uint32_t gcol = (pixval & 0x87u) |
                    ((pixval & 0x70u) >> 1) |
                    ((pixval & 0x08u) << 3);

    MyError err = vdu_pair(ws, 18);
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

// Helper for original buffer-size calculations before `buffer_area_set`.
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

static uint32_t configuredPassCount(const JobWS& jobWS)
{
    uint32_t count = jobWS.config().noPasses();
    if (count == 0)
        count = 1;
    return count;
}

static bool hasExtra32bppBuffer(const JobWS& jobWS)
{
#if MultiplePasses
    return jobWS.config().stripType() == 3;
#else
    (void)jobWS;
    return false;
#endif
}

static bool usesPassBufferCycling(const JobWS& jobWS)
{
#if MultiplePasses
    return configuredPassCount(jobWS) > 1;
#else
    (void)jobWS;
    return false;
#endif
}

// Helper for original multiple-pass sprite count calculations before `buffer_area_set`.
static uint32_t createdOutputBufferCount(const JobWS& jobWS)
{
    uint32_t count = configuredPassCount(jobWS);
    if (hasExtra32bppBuffer(jobWS))
        count += 1;

    return count;
}

static uint32_t pixelEquivalentBufferCount(const JobWS& jobWS)
{
    uint32_t count = configuredPassCount(jobWS);
    if (hasExtra32bppBuffer(jobWS))
        count += 4;

    return count;
}

static uint32_t spriteHeaderCount(const JobWS& jobWS)
{
    uint32_t count = createdOutputBufferCount(jobWS);
    if (jobWS.output().rotationId() != 0u)
        count += 1;

    return count;
}

// Helper for original sprite control-block size calculations before `buffer_area_set`.
static uint32_t spriteControlBytes(const JobWS& jobWS)
{
    return sizeof(Sprite::Area) + (jobWS.output().sprHeadSize() * spriteHeaderCount(jobWS));
}

static uint32_t spritePaletteBytes(const JobWS& jobWS)
{
#if Libra1
    if (jobWS.config().stripType() == 4 || jobWS.config().stripType() == 5)
        return 0;
#endif

    return 8u << jobWS.config().outputBpp();
}

// Helper for original sprite mode selection used by `create_buffer_sprite`.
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
    return jobWS.output().clipSize().height.raw() >> bufferpix_l2size;
}

static void setBufferName(DP::BufferSprite& buffer, uint32_t index)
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

static MyError deleteBufferSprite(JobWS& jobWS,
                                           DP::BufferSprite& buffer,
                                           CoreWS& ws)
{
    if (!buffer.hasName())
        return nullptr;

    ScopedPassthrough scopedPT(ws.m_interceptMgr, Passthrough_Sprite);
    MyError err = Sprite::deleteSprite(buffer.selector(jobWS.output().spriteArea()));
    buffer.reset();
    return err;
}

static MyError releaseBufferState(JobWS& jobWS, CoreWS& ws)
{
    MyError firstErr = restore_output_state(jobWS);

    for (uint32_t i = 1; i <= createdOutputBufferCount(jobWS); ++i) {
        MyError err = deleteBufferSprite(jobWS, jobWS.output().lineBuffer(i), ws);
        if (firstErr == nullptr && err != nullptr)
            firstErr = err;
    }
    jobWS.output().lineBuffer(0).reset();

    {
        MyError err = deleteBufferSprite(jobWS, jobWS.output().rotationBuffer(), ws);
        if (firstErr == nullptr && err != nullptr)
            firstErr = err;
    }

    jobWS.output().currentBuffer() = nullptr;

    if (jobWS.output().vduSaveArea() != nullptr) {
        MyError err = rma_free(jobWS.output().vduSaveArea());
        if (firstErr == nullptr && err != nullptr)
            firstErr = err;
        jobWS.output().vduSaveArea() = nullptr;
    }

    if (jobWS.output().ownsSpriteAreaAllocation()) {
        MyError err = rma_free(jobWS.output().spriteArea());
        if (firstErr == nullptr && err != nullptr)
            firstErr = err;
    }

    if (jobWS.output().sAreaChange() != 0u) {
        (void)XOS_ChangeDynamicArea(3, -(int32_t)jobWS.output().sAreaChange());
        jobWS.output().sAreaChange() = 0;
    }

    jobWS.output().markSpriteAreaUnavailable();
    jobWS.output().savedVduState().unset();
    jobWS.output().setBufferMarked(false);
    jobWS.output().setDumpPassImageCount(0);
    for (uint32_t i = 0; i < max_passes + 1; ++i)
        jobWS.output().dumpPassImages()[i] = nullptr;

    return firstErr;
}

// `create_buffer_sprite`
static MyError createBufferSprite(JobWS& job,
                                           DP::BufferSprite& buffer,
                                           uint32_t index,
                                           uint32_t widthPixels,
                                           uint32_t heightPixels,
                                           CoreWS& ws)
{
    setBufferName(buffer, index);

    ScopedPassthrough scopedPT(ws.m_interceptMgr, Passthrough_Sprite);
    return Sprite::create(buffer.selector(job.output().spriteArea()),
                          spritePaletteBytes(job) != 0,
                          (int)widthPixels,
                          (int)heightPixels,
                          outputBufferMode(job));
}

// Tail of `buffer_area_set`: redirect output and emit `set_sprite_output_state`.
static MyError prepareCurrentBuffer(JobWS& job, CoreWS& ws)
{
    MyError err = redirect_output(&job, ws);
    if (err != nullptr)
        return err;

#if Libra1
    if ((err = setBackgroundColour(0xffffff00u, job)) != nullptr)
        return err;
#endif

    if ((err = vdu_counted_string(kSetSpriteOutputState)) != nullptr)
        return err;

    job.disabled |= Disabled_NullClip;
    job.output().setBufferMarked(false);
    return nullptr;
}

static uint32_t scaledMpToPixels(int32_t valueMp, uint32_t dpi)
{
    if (valueMp <= 0 || dpi == 0u)
        return 0;

    int32_t product = valueMp * (int32_t)dpi;
    return (uint32_t)Divide(product, 72000);
}

static uint32_t scaledMpToPixels(OS::Millipoint valueMp, uint32_t dpi)
{
    return scaledMpToPixels(valueMp.raw(), dpi);
}

static Rect<OS::Millipoint> rectFromCorners(const Point<OS::Millipoint>& a,
                                            const Point<OS::Millipoint>& b)
{
    Rect<OS::Millipoint> rect(a, a);
    rect.unionWith(Rect<OS::Millipoint>(b, b));
    return rect;
}

static bool rectTransformState(const UserRectangle& rect,
                               uint8_t& rotationId,
                               int32_t& xScale,
                               int32_t& yScale)
{
    int32_t xx = rect.recttransform.a.raw();
    int32_t yx = rect.recttransform.b.raw();
    int32_t xy = rect.recttransform.c.raw();
    int32_t yy = rect.recttransform.d.raw();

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

static MyError computePrintArea(JobWS& job, CoreWS& ws)
{
    Rect<OS::Millipoint>& area = job.output().printArea();
    area = Rect<OS::Millipoint>(OS::Millipoint(0x7FFFFFFF),
                                OS::Millipoint(0x7FFFFFFF),
                                OS::Millipoint((int32_t)0x80000000u),
                                OS::Millipoint((int32_t)0x80000000u));
    job.output().setRotationId(0);

    // vet the rectangle list for bad rotations, figure out how wide a sprite
    // we need.
    for (UserRectangle* rect = job.rectlist.head(); rect != nullptr; rect = rect->next()) {
        uint8_t rotationId = 0;
        int32_t xScale = 0;
        int32_t yScale = 0;
        if (!rectTransformState(*rect, rotationId, xScale, yScale))
            return ws.messages.lookupError(ErrorBlock_PrintBadTransform);

        if ((rotationId & 1u) != 0u)
            job.output().setRotationId(3);

        OS::Millipoint transformedX, transformedY;
        transform_point(rect->recttransform,
                        rect->rectbox.width,
                        rect->rectbox.height,
                        transformedX,
                        transformedY);
        Point<OS::Millipoint> transformed(rect->rectbottomleft.x + transformedX,
                                          rect->rectbottomleft.y + transformedY);
        area.unionWith(rectFromCorners(rect->rectbottomleft, transformed));
    }

    if (area.isEmpty()) {
        area = Rect<OS::Millipoint>(job.pageSize.rect);
        return nullptr;
    }

    area.clipWith(job.pageSize.rect);

    return nullptr;
}

static void initialiseCurrentRectangle(CoreJobWS& coreJobWS, JobWS& jobWS)
{
    jobWS.output().currentRectRef() = coreJobWS.rectlist.head();
}

// `start_page`
static MyError startPage(int32_t copies, JobWS& jobWS, CoreWS& ws)
{
    PDumperCall call = {0};
    call.r0 = (uint32_t)copies;
    call.r1 = jobWS.jobhandle;
    call.r2 = jobWS.config().stripType();
    call.r3 = jobWS.output().topMargin();
    call.r4 = (uint32_t)(uintptr_t)&jobWS.config().pdumperWord();
    call.r5 = (uint32_t)(uintptr_t)jobWS.config().configBytes();
    call.r6 = jobWS.config().leftMargin();
    call.r7 = jobWS.info.pixelResX() | (jobWS.info.pixelResY() << 16);

    MyError err = CallPDumperForJob(jobWS, PDumperReason_StartPage, call);
    if (err == nullptr)
        jobWS.output().setCurrentLine(-(int32_t)jobWS.output().topMargin());

    return err;
}

// `end_page`
static MyError endPage(uint32_t copiesIn,
                                uint32_t* copiesOut,
                                JobWS& jobWS,
                                CoreWS& ws)
{
    PDumperCall call = {0};
    call.r0 = copiesIn;
    call.r1 = jobWS.jobhandle;
    call.r2 = jobWS.config().stripType();
    call.r3 = (uint32_t)(uintptr_t)&jobWS.config().pdumperWord();
    call.r4 = (uint32_t)(uintptr_t)jobWS.config().configBytes();

    MyError err = CallPDumperForJob(jobWS, PDumperReason_EndPage, call);
    if (err != nullptr)
        return err;

    *copiesOut = copiesIn - 1;
    return nullptr;
}

// `pagebox_real_setup`
static MyError setupPageMetrics(JobWS& job, CoreWS& ws)
{
    MyError err = computePrintArea(job, ws);
    if (err != nullptr)
        return err;

    const Rect<OS::Millipoint>& printArea = job.output().printArea();
    OS::Millipoint heightMp = printArea.height();
    OS::Millipoint topBlankMp = job.pageSize.rect.y1 - printArea.y1;
    OS::Millipoint leftBlankMp = printArea.x0 - job.pageSize.rect.x0;
    OS::Millipoint widthMp = printArea.width();

    if (heightMp <= OS::Millipoint(0) || widthMp <= OS::Millipoint(0))
        return ws.messages.lookupError(ErrorBlock_PrintRectanglesMiss);

    job.output().setTotalHeight(scaledMpToPixels(heightMp, job.info.pixelResY()));
    job.output().setTopMargin(scaledMpToPixels(topBlankMp, job.info.pixelResY()));
    job.config().setLeftMargin(scaledMpToPixels(leftBlankMp, job.info.pixelResX()));
    job.output().setLineLength(scaledMpToPixels(widthMp, job.info.pixelResX()));

    return nullptr;
}

// Helper for original dump-depth calculations before `buffer_area_set`.
static uint32_t dumpDepthRows(const JobWS& jobWS)
{
    uint32_t dumpDepth = jobWS.config().dumpDepth();
    return dumpDepth != 0u ? dumpDepth : 1u;
}

// Helper for original maximum-worthwhile strip calculation before `buffer_area_set`.
static uint32_t usefulStripGroups(const JobWS& jobWS)
{
    int32_t strips = Divide((int32_t)jobWS.output().totalHeight(),
                            (int32_t)dumpDepthRows(jobWS));
    if (strips < 0)
        strips = 0;

    return (uint32_t)strips + 1u;
}

// Helper for original bytes-per-strip calculation before `buffer_area_set`.
static uint32_t bytesPerDumpGroup(const JobWS& jobWS)
{
    uint32_t bytes = calculatePixelMemory(jobWS.output().lineLength(),
                                          dumpDepthRows(jobWS),
                                          jobWS);

#if MultiplePasses
    bytes *= pixelEquivalentBufferCount(jobWS);
#endif

    if (jobWS.output().rotationId() != 0u)
        bytes += calculatePixelMemory(jobWS.output().lineLength(),
                                      dumpDepthRows(jobWS),
                                      jobWS);

    return bytes;
}

static uint32_t maximumUsefulAreaBytes(const JobWS& jobWS)
{
    uint32_t headerBytes = sizeof(Sprite::Area) +
                           (jobWS.output().sprHeadSize() * (max_passes + 2));
    if (jobWS.output().rotationId() != 0u)
        headerBytes += jobWS.output().sprHeadSize();

    return headerBytes + (bytesPerDumpGroup(jobWS) * usefulStripGroups(jobWS));
}

static uint32_t minimumAreaBytes(const JobWS& jobWS, const CoreWS& ws)
{
    return spriteControlBytes(jobWS) + bytesPerDumpGroup(jobWS) + ws.jpeg_maxmemory;
}

static void applyConfiguredMaxMemoryLimit(uint32_t minimumBytes, uint32_t& maximumBytes)
{
    char buffer[32];
    int32_t used = sizeof(buffer) - 1;
    uint32_t maxMemKBytes = 0;

    int32_t context;
    OS::VarType type(OS::VarType_String);
    if (OS::xreadVarVal(kPDriverDPMaxMemName, buffer, used, 0, type, used, context, type) != nullptr)
        return;
    if (used <= 0 || used >= (int32_t)sizeof(buffer) - 1)
        return;

    buffer[used] = '\0';
    if (XOS_ReadUnsigned(10, buffer, maxMemKBytes) != nullptr)
        return;

    uint32_t maxMemBytes = maxMemKBytes << 10;
    if (maxMemBytes < minimumBytes)
        maxMemBytes = minimumBytes;
    if (maximumBytes > maxMemBytes)
        maximumBytes = maxMemBytes;
}

static bool tryExpandSystemSpriteArea(uint32_t minimumBytes,
                                      uint32_t maximumBytes,
                                      JobWS& jobWS,
                                      CoreWS& ws,
                                      uint32_t& stripGroupsOut)
{
    uint32_t pageSize = 0;
    if (XOS_ReadMemMapInfo(pageSize) != nullptr)
        return false;

    uint32_t availableBytes = minimumBytes;
    uint32_t slot = 0;
    if (XWimp_ClaimFreeMemory(1, availableBytes, slot) != nullptr || slot == 0u)
        return false;
    (void)pageSize;
    (void)XWimp_ClaimFreeMemory(0, availableBytes, slot);

    uint32_t leaveFreeBytes = availableBytes >> 4;
    if (leaveFreeBytes < kMinWimpLeaveBytes)
        leaveFreeBytes = kMinWimpLeaveBytes;

    uint32_t claimBytes = availableBytes > leaveFreeBytes ? availableBytes - leaveFreeBytes : 0u;
    if (claimBytes > maximumBytes)
        claimBytes = maximumBytes;
    if (claimBytes < minimumBytes)
        claimBytes = minimumBytes;
    if (claimBytes <= ws.jpeg_maxmemory)
        return false;

    claimBytes -= ws.jpeg_maxmemory;

    size_t currentSize;
    if (Sprite::getSystemSize(currentSize) != nullptr)
        return false;

    if ((uint32_t)currentSize >= kMaxSystemSpriteAreaBytes)
        return false;
    if ((uint32_t)currentSize + claimBytes > kMaxSystemSpriteAreaBytes)
        claimBytes = kMaxSystemSpriteAreaBytes - (uint32_t)currentSize;
    if (claimBytes == 0u)
        return false;

    if (XOS_ChangeDynamicArea(3, (int32_t)claimBytes) != nullptr)
        return false;

    size_t grownSize;
    if (Sprite::getSystemSize(grownSize) != nullptr)
        return false;

    uint32_t actualChange = grownSize > currentSize ? (uint32_t)(grownSize - currentSize) : 0u;
    if (actualChange <= spriteControlBytes(jobWS)) {
        if (actualChange != 0u)
            (void)XOS_ChangeDynamicArea(3, -(int32_t)actualChange);
        return false;
    }

    uint32_t pixelBytes = actualChange - spriteControlBytes(jobWS);
    stripGroupsOut = pixelBytes / bytesPerDumpGroup(jobWS);
    if (stripGroupsOut == 0u) {
        (void)XOS_ChangeDynamicArea(3, -(int32_t)actualChange);
        return false;
    }

    uint32_t usedPixelBytes = stripGroupsOut * bytesPerDumpGroup(jobWS);
    uint32_t spareBytes = pixelBytes - usedPixelBytes;
    if (spareBytes != 0u) {
        (void)XOS_ChangeDynamicArea(3, -(int32_t)spareBytes);
        actualChange -= spareBytes;
    }

    jobWS.output().spriteAreaRef() = nullptr;
    jobWS.output().sAreaChange() = actualChange;
    return true;
}

static MyError claimPrivateSpriteArea(uint32_t maximumBytes,
                                               JobWS& jobWS,
                                               CoreWS& ws,
                                               uint32_t& stripGroupsOut)
{
    uint32_t largestFree = 0;
    uint32_t totalFree = 0;
    MyError err = XOS_ModuleRMADesc(largestFree, totalFree);
    if (err != nullptr)
        return err;

    uint32_t leaveFreeBytes = totalFree >> 2;
    if (leaveFreeBytes < kMinRmaLeaveBytes)
        leaveFreeBytes = kMinRmaLeaveBytes;

    uint32_t claimableBytes = totalFree > leaveFreeBytes ? totalFree - leaveFreeBytes : 0u;
    if (largestFree > claimableBytes)
        largestFree = claimableBytes;

    if (largestFree > maximumBytes)
        largestFree = maximumBytes;
    if (largestFree <= spriteControlBytes(jobWS) + ws.jpeg_maxmemory)
        return ws.messages.lookupError(ErrorBlock_PrintNoFreeMemory);

    uint32_t pixelBytes = largestFree - spriteControlBytes(jobWS) - ws.jpeg_maxmemory;
    stripGroupsOut = pixelBytes / bytesPerDumpGroup(jobWS);

    while (stripGroupsOut > 0u) {
        uint32_t areaBytes = spriteControlBytes(jobWS) +
                             (stripGroupsOut * bytesPerDumpGroup(jobWS));
        void* block = nullptr;
        err = rma_claim(areaBytes, block);
        if (err == nullptr) {
            Sprite::Area* area = (Sprite::Area*)block;
            area->view().initialiseCheekily(areaBytes);
            jobWS.output().spriteAreaRef() = area;
            jobWS.output().sAreaChange() = 0;
            return nullptr;
        }

        --stripGroupsOut;
    }

    return ws.messages.lookupError(ErrorBlock_PrintNoFreeMemory);
}

// `buffer_area_set`
// got number of dump depth height strips in buffer in R6: create sprites
static MyError createConfiguredBuffers(uint32_t stripGroups,
                                                JobWS& jobWS,
                                                CoreWS& ws)
{
    uint32_t stripRows = stripGroups * dumpDepthRows(jobWS);
    uint32_t lineLength = jobWS.output().lineLength(); // pixels
    uint32_t nameIndex = 1;

    jobWS.output().lineBuffer(0).reset();
    for (uint32_t i = 1; i < max_passes + 2; ++i)
        jobWS.output().lineBuffer(i).reset();

    jobWS.output().rotationBuffer().reset();
    jobWS.output().setDumpPassImageCount(0);

    if (jobWS.output().rotationId() != 0u) {
        MyError err = createBufferSprite(jobWS, jobWS.output().rotationBuffer(),
                                                  nameIndex++, stripRows, lineLength, ws);
        if (err != nullptr)
            return err;
    }

    for (uint32_t pass = 1; pass <= configuredPassCount(jobWS); ++pass) {
        MyError err = createBufferSprite(jobWS, jobWS.output().lineBuffer(pass),
                                                  nameIndex++, lineLength, stripRows, ws);
        if (err != nullptr)
            return err;
    }

    if (hasExtra32bppBuffer(jobWS)) {
        MyError err = createBufferSprite(jobWS,
                                         jobWS.output().lineBuffer(configuredPassCount(jobWS) + 1u),
                                         nameIndex++, lineLength << 2, stripRows, ws);
        if (err != nullptr)
            return err;
    }

    jobWS.config().setPass(1);
    jobWS.output().lineBuffer(0).copyFrom(jobWS.output().lineBuffer(1));
    jobWS.output().currentBuffer() = &jobWS.output().lineBuffer(0);
    jobWS.output().setClipSize(Size<OS::Unit>(OS::Unit(lineLength << bufferpix_l2size),
                                              OS::Unit(stripRows << bufferpix_l2size)));
    return nullptr;
}

static MyError pageboxMemorySetup(int32_t copies,
                                           CoreJobWS& coreJobWS,
                                           JobWS& jobWS,
                                           CoreWS& ws)
{
    MyError err = releaseBufferState(jobWS, ws);
    if (err != nullptr)
        return err;

    jobWS.output().setSprHeadSize(sizeof(Sprite::Header) + spritePaletteBytes(jobWS));
    jobWS.output().setSprBlockSize(sizeof(Sprite::Area) + jobWS.output().sprHeadSize());
    jobWS.output().sAreaChange() = 0;

    uint32_t maximumBytes = maximumUsefulAreaBytes(jobWS) + ws.jpeg_maxmemory;
    uint32_t minimumBytes = minimumAreaBytes(jobWS, ws);
    applyConfiguredMaxMemoryLimit(minimumBytes, maximumBytes);

    uint32_t stripGroups = 0;
    if (!tryExpandSystemSpriteArea(minimumBytes, maximumBytes, jobWS, ws, stripGroups)) {
        err = claimPrivateSpriteArea(maximumBytes, jobWS, ws, stripGroups);
        if (err != nullptr)
            return err;
    }

    err = createConfiguredBuffers(stripGroups, jobWS, ws);
    if (err != nullptr) {
        (void)releaseBufferState(jobWS, ws);
        return err;
    }

    int saveAreaBytes = 0;
    {
        ScopedPassthrough scopedPT(ws.m_interceptMgr, Passthrough_Sprite);
        err = Sprite::readSaveAreaSize(jobWS.output().lineBuffer(0).selector(jobWS.output().spriteArea()),
                                       saveAreaBytes);
    }
    if (err != nullptr) {
        (void)releaseBufferState(jobWS, ws);
        return err;
    }

    if (saveAreaBytes <= 0) {
        (void)releaseBufferState(jobWS, ws);
        return ws.messages.lookupError(ErrorBlock_PrintNoFreeMemory);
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

static MyError resolveBufferImage(const JobWS& jobWS,
                                           const DP::BufferSprite& buffer,
                                           uint8_t*& imageOut,
                                           uint32_t& rowBytesOut,
                                           uint32_t& rowsOut,
                                           CoreWS& ws)
{
    Sprite::ResolvedSelector resolved;
    ScopedPassthrough scopedPT(ws.m_interceptMgr, Passthrough_Sprite);
    MyError err = buffer.selector(jobWS.output().spriteArea()).resolve(resolved);
    if (err != nullptr)
        return err;

    Sprite::HeaderView header(*resolved.header());
    imageOut = header.imagePtr();
    rowBytesOut = (uint32_t)header.rowBytes();
    rowsOut = header.height();
    return nullptr;
}

static MyError prepareDumpSource(JobWS& jobWS,
                                          uintptr_t& dumpData,
                                          uint32_t& rowBytes,
                                          uint32_t& bufferRows,
                                          CoreWS& ws)
{
    jobWS.output().setDumpPassImageCount(0);

    if (!usesPassBufferCycling(jobWS)) {
        uint8_t* image = nullptr;
        MyError err = resolveBufferImage(jobWS,
                                                  jobWS.output().lineBuffer(0),
                                                  image,
                                                  rowBytes,
                                                  bufferRows,
                                                  ws);
        if (err != nullptr)
            return err;

        dumpData = (uintptr_t)image;
        return nullptr;
    }

    uint32_t imageIndex = 0;
    for (uint32_t pass = 1; pass <= configuredPassCount(jobWS); ++pass) {
        uint8_t* image = nullptr;
        uint32_t passRowBytes = 0;
        uint32_t passRows = 0;
        MyError err = resolveBufferImage(jobWS,
                                                  jobWS.output().lineBuffer(pass),
                                                  image,
                                                  passRowBytes,
                                                  passRows,
                                                  ws);
        if (err != nullptr)
            return err;

        jobWS.output().dumpPassImages()[imageIndex++] = image;
        rowBytes = passRowBytes;
        bufferRows = passRows;
    }

    if (hasExtra32bppBuffer(jobWS)) {
        uint8_t* image = nullptr;
        uint32_t expandedRowBytes = 0;
        MyError err = resolveBufferImage(jobWS,
                                         jobWS.output().lineBuffer(configuredPassCount(jobWS) + 1u),
                                         image,
                                         expandedRowBytes,
                                         bufferRows,
                                         ws);
        if (err != nullptr)
            return err;

        jobWS.output().dumpPassImages()[imageIndex++] = image;
        rowBytes = expandedRowBytes >> 2;
    }

    jobWS.output().setDumpPassImageCount(imageIndex);
    dumpData = (uintptr_t)jobWS.output().dumpPassImages();
    return nullptr;
}

static void advanceDumpSource(JobWS& jobWS,
                              uintptr_t& dumpData,
                              uint32_t rowBytes,
                              uint32_t rowsDumped)
{
    uint32_t step = rowBytes * rowsDumped;

    if (jobWS.output().dumpPassImageCount() == 0u) {
        dumpData += step;
        return;
    }

    for (uint32_t pass = 0; pass < configuredPassCount(jobWS); ++pass)
        jobWS.output().dumpPassImages()[pass] += step;

    if (hasExtra32bppBuffer(jobWS))
        jobWS.output().dumpPassImages()[configuredPassCount(jobWS)] += step << 2;
}

static MyError dumpOneChunk(JobWS& jobWS,
                            uintptr_t dumpData,
                            int32_t& rowsRemaining,
                            uint32_t rowBytes,
                            int32_t& rowsDumped,
                            CoreWS& ws)
{
    int32_t chunkRows = (int32_t)dumpDepthRows(jobWS);
    while (chunkRows < 32)
        chunkRows <<= 1;

    int32_t rowsToDump = rowsRemaining;
    if (rowsToDump > chunkRows)
        rowsToDump = chunkRows;

    PDumperCall call = {0};
    call.r0 = (uint32_t)dumpData;
    call.r1 = jobWS.jobhandle;
    call.r2 = jobWS.config().stripType();
    call.r3 = jobWS.output().lineLength();
    call.r4 = (uint32_t)rowsToDump;
    call.r5 = rowBytes;
    call.r6 = jobWS.output().halftoneWord();
    call.r7 = (uint32_t)(uintptr_t)jobWS.config().configBytes();
    call.r8 = (uint32_t)(uintptr_t)&jobWS.config().pdumperWord();

    MyError err = CallPDumperForJob(jobWS, PDumperReason_OutputDump, call);
    if (err != nullptr)
        return err;

    rowsRemaining -= rowsToDump;
    rowsDumped = rowsToDump;
    return nullptr;
}

static MyError dumpCurrentBuffer(JobWS& jobWS, CoreWS& ws)
{
    MyError err = restore_output_state(jobWS);
    if (err != nullptr)
        return err;

    Sprite::ResolvedSelector resolved;
    {
        ScopedPassthrough scopedPT(ws.m_interceptMgr, Passthrough_Sprite);
        err = jobWS.output().lineBuffer(0).selector(jobWS.output().spriteArea()).resolve(resolved);
        if (err != nullptr)
            return err;

        err = Sprite::removeLeftHandWastage(resolved);
        if (err != nullptr)
            return err;
    }

    uint32_t bufferRows = 0;
    int32_t rowsRemaining = (int32_t)jobWS.output().totalHeight() -
                            (int32_t)jobWS.output().currentLine();
    if (rowsRemaining < 0)
        rowsRemaining = 0;

    uintptr_t dumpData = 0;
    uint32_t rowBytes = 0;
    err = prepareDumpSource(jobWS, dumpData, rowBytes, bufferRows, ws);
    if (err != nullptr)
        return err;

    if (rowsRemaining > (int32_t)bufferRows)
        rowsRemaining = (int32_t)bufferRows;

    while (rowsRemaining > 0) {
        int32_t rowsDumped = 0;
        err = dumpOneChunk(jobWS, dumpData, rowsRemaining, rowBytes, rowsDumped, ws);
        if (err != nullptr)
            return err;

        if (rowsRemaining > 0)
            advanceDumpSource(jobWS, dumpData, rowBytes, (uint32_t)rowsDumped);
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

static void swapClipDimensions(JobWS& jobWS)
{
    const Size<OS::Unit>& clipSize(jobWS.output().clipSize());
    jobWS.output().setClipSize(Size<OS::Unit>(clipSize.height, clipSize.width));
}

static MyError finalisePreparedBuffer(JobWS& jobWS,
                                               CoreWS& ws)
{
    if (jobWS.output().currentBuffer() != &jobWS.output().lineBuffer(0)) {
        DP::BufferSprite* rotatedBuffer = jobWS.output().currentBuffer();
        bool useFastCopy = copysprite_withrotate_uses_fast_path(&jobWS,
                                                                *rotatedBuffer,
                                                                jobWS.output().lineBuffer(0),
                                                                ws);

        MyError err = nullptr;
        if (!useFastCopy) {
            err = flip_buffer(&jobWS, ws);
            if (err != nullptr)
                return err;
        }

        jobWS.output().currentBuffer() = &jobWS.output().lineBuffer(0);
        swapClipDimensions(jobWS);

        err = do_copysprite_withrotate(&jobWS,
                                       *rotatedBuffer,
                                       jobWS.output().lineBuffer(0),
                                       ws);
        if (err != nullptr)
            return err;
    } else {
        MyError err = flip_buffer(&jobWS, ws);
        if (err != nullptr)
            return err;
    }

    jobWS.output().setRotationId(0);
    return nullptr;
}

static MyError prepareCurrentRectangleBuffer(JobWS& jobWS,
                                                      CoreWS& ws)
{
    if ((jobWS.output().rotationId() & 1) != 0) {
        MyError err = restore_output_state(jobWS);
        if (err != nullptr)
            return err;

        if (jobWS.output().bufferMarked()) {
            err = copysprite_withrotate(&jobWS,
                                        jobWS.output().lineBuffer(0),
                                        jobWS.output().rotationBuffer(),
                                        ws);
            if (err != nullptr)
                return err;
        }

        jobWS.output().currentBuffer() = &jobWS.output().rotationBuffer();
        if (jobWS.output().bufferMarked())
            err = redirect_output(&jobWS, ws);
        else
            err = prepareCurrentBuffer(jobWS, ws);
        if (err != nullptr)
            return err;

        uint8_t savedRotationId = jobWS.output().rotationId();
        jobWS.output().setRotationId(6);
        err = flip_buffer(&jobWS, ws);
        jobWS.output().setRotationId(savedRotationId);
        if (err != nullptr)
            return err;

        swapClipDimensions(jobWS);
    }

    return flip_buffer(&jobWS, ws);
}

static MyError prepareRectangle(const UserRectangle& rect,
                                         JobWS& jobWS,
                                         CoreJobWS& coreJobWS,
                                         bool& prepared,
                                         Rect<OS::Unit>& boxOut,
                                         CoreWS& ws)
{
    prepared = false;

    uint8_t rotationId = 0;
    int32_t xScaleFactor = 0;
    int32_t yScaleFactor = 0;
    if (!rectTransformState(rect, rotationId, xScaleFactor, yScaleFactor))
        return nullptr;

    const Rect<OS::Millipoint>& printArea = jobWS.output().printArea();
    int32_t stripTopPixels = (int32_t)jobWS.output().totalHeight() -
                             (int32_t)jobWS.output().currentLine();
    int32_t stripBottomPixels = stripTopPixels - (int32_t)currentStripRows(jobWS);

    int32_t top = Divide(stripTopPixels * 72000,
                         (int32_t)coreJobWS.info.pixelResY()) + printArea.y0.raw();
    int32_t bottom = Divide(stripBottomPixels * 72000,
                            (int32_t)coreJobWS.info.pixelResY()) + printArea.y0.raw();
    int32_t left = printArea.x0.raw() - rect.rectbottomleft.x.raw();
    int32_t right = printArea.x1.raw() - rect.rectbottomleft.x.raw();
    bottom -= rect.rectbottomleft.y.raw();
    top -= rect.rectbottomleft.y.raw();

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

    transformedLeft = divide_and_scale(left, xScaleFactor);
    transformedRight = divide_and_scale(right, xScaleFactor);
    transformedBottom = divide_and_scale(bottom, yScaleFactor);
    transformedTop = divide_and_scale(top, yScaleFactor);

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

    int32_t rectWidthMp = rect.rectbox.width.raw() * 400;
    int32_t rectHeightMp = rect.rectbox.height.raw() * 400;
    if (transformedRight < 0 || transformedTop < 0)
        return nullptr;
    if (transformedLeft > rectWidthMp || transformedBottom > rectHeightMp)
        return nullptr;

    boxOut = Rect<OS::Unit>(OS::Unit(Divide(transformedLeft, 400) - 2),
                            OS::Unit(Divide(transformedBottom, 400) - 2),
                            OS::Unit(Divide(transformedRight, 400) + 2),
                            OS::Unit(Divide(transformedTop, 400) + 2));

    int32_t xDpi = (rotationId & 1u) ? (int32_t)coreJobWS.info.pixelResY()
                                     : (int32_t)coreJobWS.info.pixelResX();
    int32_t yDpi = (rotationId & 1u) ? (int32_t)coreJobWS.info.pixelResX()
                                     : (int32_t)coreJobWS.info.pixelResY();
    int32_t currentXScale = xScaleFactor * xDpi;
    int32_t currentYScale = yScaleFactor * yDpi;

    jobWS.output().setRotationId(rotationId);
    jobWS.output().setCurrentScale(currentXScale, currentYScale);
    jobWS.output().setCurrentOffset(scaledOriginOffset(originXMp, currentXScale),
                                    scaledOriginOffset(originYMp, currentYScale));

    MyError err = prepareCurrentRectangleBuffer(jobWS, ws);
    if (err != nullptr)
        return err;

    coreJobWS.usersbg = rect.rectanglebg;
    coreJobWS.usersoffset = rect.rectoffset;
    coreJobWS.usersbox = rect.rectbox;
    coreJobWS.userstransform = rect.recttransform;
    coreJobWS.usersbottomleft = rect.rectbottomleft;

    prepared = true;
    return nullptr;
}

MyError pagebox_setup(int32_t copies,
                      uint32_t page_sequence,
                      const char* page_number,
                      CoreJobWS& coreJob)
{
    (void)page_sequence;
    (void)page_number;

    CoreWS& ws = CoreWS::instance();
    JobWS& job(toJobWS(coreJob));

    if (ws.isCountingPass())
        ws.counting_nextrect = coreJob.rectlist.head();

    ws.jpeg_maxmemory = 0; // ready to find max.

    MyError err = setupPageMetrics(job, ws);
    if (err != nullptr)
        return err;

    if (ws.isCountingPass())
        return nullptr;

    // allocate memory now, if no pre-scan
    return pageboxMemorySetup(copies, job, ws);
}

// Device.h entry point
MyError pagebox_nextbox(uint32_t& copies,
                        uint32_t& rectId,
                        Rect<OS::Unit>& box,
                        CoreJobWS& coreJobWS)
{
    MyError err;
    CoreWS& ws = CoreWS::instance();
    JobWS& job(toJobWS(coreJobWS));

    if (ws.isCountingPass()) {
        UserRectangle* rect = ws.counting_nextrect;
        if (rect != nullptr) {
            // `pagebox_nextbox_morecounting`
            ws.counting_nextrect = rect->next();

            rectId = rect->rectangleid;
            box = Rect<OS::Unit>(rect->rectoffset, rect->rectbox);

            return nullptr;
        }

        ws.m_countingPass = false; // counting done if nextrect=0

        // allocate memory now
        if ((err = pageboxMemorySetup(copies, job, ws)) != nullptr)
            return err;

        // Continue with `pagebox_real_nextbox`.
    }

    // `pagebox_real_nextbox`
    if ((err = finalisePreparedBuffer(job, ws)) != nullptr)
        return err;

    UserRectangle* rect = job.output().currentRect();
    Rect<OS::Unit> preparedBox;
    for (;;) {
        while (rect != nullptr) {
            job.output().currentRectRef() = rect->next();

            bool prepared = false;
            err = prepareRectangle(*rect,
                                   job,
                                   prepared,
                                   preparedBox,
                                   ws);
            if (err != nullptr)
                return err;

            if (prepared) {
                err = pagebox_setmaxbox(job);
                if (err != nullptr)
                    return err;

                rectId = rect->rectangleid;
                box = preparedBox;

                job.output().setBufferMarked(true);

                return nullptr;
            }

            rect = job.output().currentRect();
        }

        err = nullptr;
        if (usesPassBufferCycling(jobWS)) {
            uint8_t nextPass = job.config().pass() + 1u;
            bool wrapped = false;
            if (nextPass > configuredPassCount(job)) {
                nextPass = 1u;
                wrapped = true;
            }

            job.config().setPass(nextPass);
            job.output().lineBuffer(0).copyFrom(job.output().lineBuffer(nextPass));

            if (!wrapped) {
                err = restore_output_state(job);
                if (err != nullptr)
                    return err;

                err = prepareCurrentBuffer(job, ws);
                if (err != nullptr)
                    return err;

                initialiseCurrentRectangle(job);
                rect = job.output().currentRect();
                continue;
            }
        }

        err = dumpCurrentBuffer(job, ws);
        if (err != nullptr)
            return err;

        err = prepareCurrentBuffer(job, ws);
        if (err != nullptr)
            return err;

        job.output().setCurrentLine((int32_t)job.output().currentLine() +
                                    (int32_t)currentStripRows(job));

        if (job.output().currentLine() < job.output().totalHeight()) {
            initialiseCurrentRectangle(job);
            rect = job.output().currentRect();
            continue;
        }

        uint32_t nextCopies = 0;
        err = endPage(copies, &nextCopies, job, ws);
        if (err != nullptr)
            return err;

        if (nextCopies == 0) {
            copies = 0;
            return nullptr;
        }

        if ((err = pageboxMemorySetup(nextCopies, job, ws)) != nullptr)
            return err;

        initialiseCurrentRectangle(job);
        rect = job.output().currentRect();
    }
}

MyError pagebox_setmaxbox(CoreJobWS& coreJobWS)
{
    CoreJobWS& jobWS(coreJobWS);
    Point<OS::Unit> zero(0, 0);
    Rect<OS::Unit> clipBox(zero, jobWS.usersbox);

    return pagebox_setnewbox(clipBox, coreJobWS);
}

static Rect<OS::Unit> scaleBox(const Rect<OS::Unit>& box, JobWS& job)
{
    Rect<Draw::Unit> t(XScale(Draw::fromOSUnit(box.x0), job),
                       YScale(Draw::fromOSUnit(box.y0), job),
                       XScale(Draw::fromOSUnit(box.x1), job),
                       YScale(Draw::fromOSUnit(box.y1), job));

    t.offsetBy(job.output().currentOffset());

    return Rect<OS::Unit>(toOSUnit(t.x0), toOSUnit(t.y0), toOSUnit(t.x1), toOSUnit(t.y1));
}

static OS::Unit scaleBoxY(JobWS& job, OS::Unit y)
{
    return OS::Unit((YScale(y.raw() << 8, job) -
                     (int32_t)job.output().currentOffset().dy.raw()) >> 8);
}

static void alignBoxEdges(Rect<OS::Unit>& rect)
{
    rect.x0 = OS::Unit(rect.x0.raw() & ~((int32_t)bufferpix_mask));
    rect.y0 = OS::Unit(rect.y0.raw() & ~((int32_t)bufferpix_mask));
    rect.x1 = OS::Unit(rect.x1.raw() & ~((int32_t)bufferpix_mask));
    rect.y1 = OS::Unit(rect.y1.raw() & ~((int32_t)bufferpix_mask));
}

static void orderBox(Rect<OS::Unit>& box)
{
    if (box.x0 > box.x1) {
        OS::Unit t = box.x0;
        box.x0 = box.x1;
        box.x1 = t;
    }
    if (box.y0 > box.y1) {
        OS::Unit t = box.y0;
        box.y0 = box.y1;
        box.y1 = t;
    }
}

MyError pagebox_setnewbox(const Rect<OS::Unit>& box, CoreJobWS& coreJobWS)
{
    JobWS& jobWS(toJobWS(coreJobWS));

    Rect<OS::Unit> scaledBox(scaleBox(box, jobWS));

    alignBoxEdges(scaledBox);
    orderBox(scaledBox);

    Point<OS::Unit> zero(0,0);
    Rect<OS::Unit> bounds(zero, jobWS.output().clipSize());

    if (scaledBox.x1 < bounds.x0 || scaledBox.y1 < bounds.y0 ||
        scaledBox.x0 > bounds.x1 || scaledBox.y0 > bounds.y1) {
        coreJobWS.disabled |= Disabled_NullClip;
        return nullptr;
    }

    coreJobWS.disabled &= ~Disabled_NullClip;
    scaledBox.clipWith(bounds);

    scaledBox.x1 -= OS::Unit(1);
    scaledBox.y1 -= OS::Unit(1);

    MyError err;
    if ((err = vdu_char(24)) != nullptr)
        return err;
    if ((err = vdu_pair((uint32_t)scaledBox.x0.raw())) != nullptr)
        return err;
    if ((err = vdu_pair((uint32_t)scaledBox.y0.raw())) != nullptr)
        return err;
    if ((err = vdu_pair((uint32_t)scaledBox.x1.raw())) != nullptr)
        return err;
    return vdu_pair((uint32_t)scaledBox.y1.raw());
}

MyError pagebox_cleartobg(CoreJobWS& coreJob)
{
    JobWS& job(toJobWS(coreJob));
    if ((job.disabled & Disabled_NullClip) != 0)
        return nullptr;

    MyError err = setBackgroundColour((uint32_t)job.usersbg, job);
    if (err != nullptr)
        return err;

    return vdu_char(16);
}
