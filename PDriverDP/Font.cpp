#include "kernel.h"
#include "Core/PDriver.h"

#include "Colour.h"
#include "Constants.h"
#include "JobWS.h"
#include "PDriverDP.h"
#include "Private.h"

#include "Core/Colour.h"
#include "Core/Constants.h"
#include "Core/Intercept.h"
#include "Core/Workspace.h"

#include "swis.h"

struct DpFontPaintBlock {
    int32_t spaceAddX;
    int32_t spaceAddY;
    int32_t charAddX;
    int32_t charAddY;
    int32_t ruboutX0;
    int32_t ruboutY0;
    int32_t ruboutX1;
    int32_t ruboutY1;
};

static JobWS& currentJobWS(CoreWS& ws)
{
    return toJobWS(*ws.currentJob());
}

static const JobWS& currentJobWS(const CoreWS& ws)
{
    return toJobWS(*ws.currentJob());
}

static uint32_t stripType(const CoreWS& ws)
{
    return currentJobWS(ws).config().stripType();
}

static bool useTrueColourFontPalette(const CoreWS& ws)
{
    uint32_t type = stripType(ws);
    return type == 4u || type == 5u;
}

static uint32_t pixval256toRgb(uint32_t pixval, const CoreWS& ws)
{
#if MonoBufferOK
#if NbppBufferOK
    if (currentJobWS(ws).config().outputBpp() != 8u)
        return pixval;
#else
    if (currentJobWS(ws).config().use1bpp() != 0u)
        return pixval;
#endif
#endif

    uint32_t low2 = pixval & 0x3u;
    uint32_t red = (pixval & 0x07u) | ((pixval & 0x10u) >> 1);
    uint32_t green = low2 | ((pixval & 0x60u) >> 3);
    uint32_t blue = low2 | ((pixval & 0x88u) >> 3);

    blue = (blue << 4) & 0xF0u;
    return ((blue << 16) | (green << 20) | (red << 12));
}

static MyError fontSetColours(CoreWS& ws)
{
    JobWS& jobWS(currentJobWS(ws));

#if MonoBufferOK
#if NbppBufferOK
    if (jobWS.config().outputBpp() != 8u)
#else
    if (jobWS.config().use1bpp() != 0u)
#endif
    {
        AutoPassthrough autoPassthrough(ws.m_interceptMgr, Passthrough_ColTrans);
        return _swix(Font_SetFontColours, _INR(0,3),
                     0u, jobWS.m_fontBG, jobWS.m_fontFG, 0u);
    }
#endif

    AutoPassthrough autoPassthrough(ws.m_interceptMgr, Passthrough_ColTrans);
    return _swix(Font_SetPalette, _INR(1,6),
                 0u, 0u, 0u, jobWS.m_fontBG, jobWS.m_fontFG, 0u);
}

static MyError fontSetScaleFactor(JobWS& jobWS)
{
    int32_t xFactor = 0;
    int32_t yFactor = 0;
    MyError err = _swix(Font_ReadScaleFactor,
                                 _OUTR(1,2),
                                 &xFactor, &yFactor);
    if (err != nullptr)
        return err;

    int32_t* previousScale = jobWS.prevFontScaleWords();
    previousScale[0] = xFactor;
    previousScale[1] = yFactor;

    yFactor = YScale(&jobWS, 180);
    yFactor = Divide(72000, yFactor);
    if (yFactor == 0)
        yFactor = 1;

    xFactor = XScale(&jobWS, 180);
    xFactor = Divide(72000, xFactor);
    if (xFactor == 0)
        xFactor = 1;

    return _swix(Font_SetScaleFactor, _INR(1,2), xFactor, yFactor);
}

static MyError fontRestoreScale(JobWS& jobWS)
{
    int32_t* previousScale = jobWS.prevFontScaleWords();
    return _swix(Font_SetScaleFactor, _INR(1,2),
                 previousScale[0], previousScale[1]);
}

static void copyWidthValue(uint8_t*& out,
                           uint32_t widthFlags,
                           int32_t value,
                           bool signedValue)
{
    if (widthFlags == FontPaintFlag_16bit) {
        uint16_t word = (uint16_t)value;
        out[0] = (uint8_t)(word & 0xFFu);
        out[1] = (uint8_t)(word >> 8);
        out += 2;
        return;
    }

    if (widthFlags == FontPaintFlag_32bit) {
        uint32_t word = (uint32_t)value;
        out[0] = (uint8_t)(word & 0xFFu);
        out[1] = (uint8_t)((word >> 8) & 0xFFu);
        out[2] = (uint8_t)((word >> 16) & 0xFFu);
        out[3] = (uint8_t)(word >> 24);
        out += 4;
        return;
    }

    if (signedValue)
        *out++ = (uint8_t)(int8_t)value;
    else
        *out++ = (uint8_t)value;
}

MyError font_declare(const char* name,
                              uint32_t flags,
                              CoreWS& ws)
{
    (void)name;
    (void)flags;
    (void)ws;
    return nullptr;
}

MyError font_fg(uint32_t gcol, CoreWS& ws)
{
    JobWS& jobWS = currentJobWS(ws);
    jobWS.m_fontFgGcol = (uint8_t)gcol;
    return font_coloffset((int32_t)jobWS.m_fontColourOffset, ws);
}

MyError font_coloffset(int32_t offset, CoreWS& ws)
{
    JobWS& jobWS = currentJobWS(ws);
    jobWS.m_fontColourOffset = (uint8_t)offset;

    if (jobWS.m_fontFgGcol == 0xFFu)
        return nullptr;

    uint32_t gcol = (jobWS.m_fontFgGcol + offset) & 15u;
    uint32_t rgb = pixval_lookup(gcol, jobWS);
    return font_absfg(rgb, ws);
}

MyError font_absfg(uint32_t bbGGRR00, CoreWS& ws)
{
    JobWS& jobWS = currentJobWS(ws);
    jobWS.m_fontFgGcol = 0xFFu;

    if (useTrueColourFontPalette(ws)) {
        jobWS.m_fontFG = bbGGRR00;
        return nullptr;
    }

    uint32_t pixval = colour_rgbtopixval(bbGGRR00, ws);
    jobWS.m_fontFG = pixval256toRgb(pixval, ws);
    return nullptr;
}

MyError font_bg(uint32_t gcol, CoreWS& ws)
{
    uint32_t rgb = pixval_lookup(gcol, *ws.currentJob());
    return font_absbg(rgb, ws);
}

MyError font_absbg(uint32_t bbGGRR00, CoreWS& ws)
{
    JobWS& jobWS = currentJobWS(ws);

    if (useTrueColourFontPalette(ws)) {
        jobWS.m_fontBG = bbGGRR00;
        return nullptr;
    }

    uint32_t pixval = colour_rgbtopixval(bbGGRR00, ws);
    jobWS.m_fontBG = pixval256toRgb(pixval, ws);
    return nullptr;
}

MyError font_savecolours(CoreWS& ws)
{
    (void)ws;
    return nullptr;
}

MyError font_stringstart(uint32_t* maxCharsMinus1,
                                  uint32_t* passes,
                                  CoreWS& ws)
{
    JobWS& jobWS = currentJobWS(ws);
    Passthrough savedPassthrough = ws.m_interceptMgr.getPassthrough();
    jobWS.m_stashedPassthrough = (uint8_t)savedPassthrough;
    ws.m_interceptMgr.setPassthrough(Passthrough(savedPassthrough | Passthrough_Wrch | Passthrough_Draw));

    uint32_t widthFlags = ws.fontPaint().m_initialFlags &
                          (FontPaintFlag_16bit | FontPaintFlag_32bit);
    uint32_t available = jobWS.plot().fontChunkBufferBytes();
    if (widthFlags == FontPaintFlag_16bit)
        available -= 8u;
    else if (widthFlags == FontPaintFlag_32bit)
        available -= 16u;
    else
        available -= 4u;

    if (maxCharsMinus1 != nullptr)
        *maxCharsMinus1 = available;
    if (passes != nullptr)
        *passes = 1u;

    return nullptr;
}

MyError font_passstart(uint32_t pass, CoreWS& ws)
{
    (void)pass;
    (void)ws;
    return nullptr;
}

MyError font_paintchunk(const uint8_t* chunk,
                                 const Point<OS::Millipoint>& position,
                                 uint32_t length,
                                 uint32_t pass,
                                 CoreWS& ws)
{
    (void)pass;

    if ((ws.currentJob()->disabled & Disabled_NullClip) != 0u)
        return nullptr;

    int32_t x = position.x.raw();
    int32_t y = position.y.raw();
    JobWS& jobWS = currentJobWS(ws);
    FontPaintState& fontPaint = ws.fontPaint();
    MyError err = fontSetScaleFactor(jobWS);
    if (err != nullptr)
        return err;

    err = fontSetColours(ws);
    if (err != nullptr) {
        (void)fontRestoreScale(jobWS);
        return err;
    }

    uint8_t* slavedFonts = jobWS.slavedFonts();
    uint32_t masterFont = fontPaint.m_font & 0xFFu;
    FontHandle slaveFont = slavedFonts[masterFont];
    if (slaveFont == 0u) {
        uint8_t* buffer = jobWS.plot().fontChunkBuffer();
        int32_t xSize = 0;
        int32_t ySize = 0;
        err = _swix(Font_ReadDefn,
                    _IN(0) | _IN(1) | _IN(3) | _OUT(2) | _OUT(3),
                    fontPaint.m_font,
                    buffer,
                    0x4C4C5546u,
                    &xSize,
                    &ySize);
        if (err != nullptr) {
            (void)fontRestoreScale(jobWS);
            return err;
        }

        uint32_t foundFont = 0;
        err = _swix(Font_FindFont,
                    _INR(1,5) | _OUT(0),
                    buffer, xSize, ySize, 0u, 0u,
                    &foundFont);
        if (err != nullptr) {
            (void)fontRestoreScale(jobWS);
            return err;
        }

        slaveFont = foundFont;
        slavedFonts[masterFont] = (uint8_t)foundFont;
    }

    err = _swix(Font_SetFont, _IN(0), slaveFont);
    if (err != nullptr) {
        (void)fontRestoreScale(jobWS);
        return err;
    }

    uint32_t widthFlags = fontPaint.m_flags &
                          (FontPaintFlag_16bit | FontPaintFlag_32bit);
    uint8_t* buffer = jobWS.plot().fontChunkBuffer();

    copyWidthValue(buffer, widthFlags, 25, false);
    copyWidthValue(buffer, widthFlags, fontPaint.m_underlinePosition.raw(), true);
    copyWidthValue(buffer, widthFlags, fontPaint.m_underlineThickness.raw(), false);

    memcpy(buffer, chunk, length);
    buffer += length;

    if (widthFlags == FontPaintFlag_16bit) {
        buffer[0] = 0;
        buffer[1] = 0;
    } else if (widthFlags == FontPaintFlag_32bit) {
        buffer[0] = 0;
        buffer[1] = 0;
        buffer[2] = 0;
        buffer[3] = 0;
    } else {
        buffer[0] = 0;
    }

    int32_t originX = (int32_t)jobWS.output().currentXOffset();
    int32_t originY = (int32_t)jobWS.output().currentYOffset();
    originX &= ~(((1 << bufferpix_l2size) - 1) << 8);
    originY &= ~(((1 << bufferpix_l2size) - 1) << 8);
    originX >>= 8;
    originY >>= 8;
    err = _swix(Font_Converttopoints,
                _INR(1,2) | _OUTR(1,2),
                originX, originY,
                &originX, &originY);
    if (err != nullptr) {
        (void)fontRestoreScale(jobWS);
        return err;
    }

    DpFontPaintBlock* paintBlock = (DpFontPaintBlock*)(void *)jobWS.fontCoordBlockWords();
    paintBlock->spaceAddX = fontPaint.m_adjustments.m_spaceAddX.raw();
    paintBlock->spaceAddY = fontPaint.m_adjustments.m_spaceAddY.raw();
    paintBlock->charAddX = fontPaint.m_adjustments.m_charAddX.raw();
    paintBlock->charAddY = fontPaint.m_adjustments.m_charAddY.raw();
    
    paintBlock->ruboutX0 = fontPaint.m_ruboutStart.raw() - originX;
    paintBlock->ruboutY0 = fontPaint.m_ruboutBox.y0.raw() - originY;
    paintBlock->ruboutX1 = fontPaint.m_ruboutEnd.raw() - originX;
    paintBlock->ruboutY1 = fontPaint.m_ruboutBox.y1.raw() - originY;

    uint32_t flags = fontPaint.m_flags | FontPaintFlag_CoordsBlk;
    flags &= ~(FontPaintFlag_Justify | FontPaintFlag_Mpoint);

    err = _swix(Font_Paint,
                _INR(0,7),
                slaveFont,
                jobWS.plot().fontChunkBuffer(),
                flags,
                x - originX,
                y - originY,
                paintBlock,
                fontPaint.m_matrix.raw(),
                length);

    MyError restoreErr = fontRestoreScale(jobWS);
    return err != nullptr ? err : restoreErr;
}

MyError font_passend(uint32_t pass, CoreWS& ws)
{
    (void)pass;
    (void)ws;
    return nullptr;
}

MyError font_stringend(CoreWS& ws)
{
    JobWS& jobWS = currentJobWS(ws);
    ws.m_interceptMgr.setPassthrough((Passthrough)jobWS.m_stashedPassthrough);
    return nullptr;
}

MyError font_losefont(FontHandle handle, CoreWS& ws)
{
    JobWS& jobWS = currentJobWS(ws);
    uint8_t* slavedFonts = jobWS.slavedFonts();

    if (handle != 0u) {
        uint32_t index = handle & 0xFFu;
        FontHandle slave = slavedFonts[index];
        slavedFonts[index] = 0;
        if (slave != 0u)
            return _swix(Font_LoseFont, _IN(0), slave);
        return nullptr;
    }

    for (uint32_t index = 255u; index != 0u; --index) {
        FontHandle slave = slavedFonts[index];
        slavedFonts[index] = 0;
        if (slave != 0u) {
            MyError err = _swix(Font_LoseFont, _IN(0), slave);
            if (err != nullptr)
                return err;
        }
    }

    return nullptr;
}

void font_fontslost(CoreWS& ws)
{
    JobWS& jobWS = currentJobWS(ws);
    memset(jobWS.slavedFonts(), 0, 256u);
}
