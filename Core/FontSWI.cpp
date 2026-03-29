#include "cmhg.h"

#include "Core/Constants.h"
#include "Core/Device.h"
#include "Core/Error.h"
#include "Core/FontPaint.h"
#include "Core/FontPaintStream.h"
#include "Core/Intercept.h"
#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/OS.h"
#include "Core/PDriver.h"
#include "Core/Workspace.h"

#include "RLib/OS/Error.h"
#include "RLibX/Font/Identifier.h"
#include "RLibX/Font/ReadDefn.h"

#include <string.h>

enum {
    FontReason_LoseFont = 0x02u,
    FontReason_Paint = 0x06u,
    FontReason_SetFontColours = 0x12u,
    FontReason_SetPalette = 0x13u
};

static const uint32_t kBitClear = FontPaintFlag_CoordsBlk |
                                  FontPaintFlag_Matrix |
                                  FontPaintFlag_Length |
                                  FontPaintFlag_UseHandle |
                                  FontPaintFlag_Mpoint;

// Called every char(!). Determines if the font handle's changed,
// if not returns the previous is-utf8 flag.
class FontUtf8Cache
{
public:
    FontUtf8Cache() : m_font(0), m_utf8(false) {}

    MyError lookup(FontHandle font);

    bool isUtf8() const { return m_utf8; }

private:
    FontHandle m_font;
    bool m_utf8;
};

MyError FontUtf8Cache::lookup(FontHandle font)
{
    if (m_font == font)
        return nullptr;

    Font::ReadDefn defn;

    MyError err = defn.init(font);
    if (err)
        return err;

    Font::Identifier id = defn.getIdentifier();

    m_utf8 = id.fieldEqualsAscii('E', "utf8");
    m_font = font;

    return nullptr;
}

static MyError fontswi_paint_scanstring(FontPaintFlag flags,
                                        const uint8_t* string,
                                        uint32_t length,
                                        int32_t& scan_x,
                                        int32_t& scan_y,
                                        uint32_t& split_count)
{
    uint32_t scan_flags = 0x140120u;
#if UCSText
    scan_flags |= flags & (FontPaintFlag_16bit | FontPaintFlag_32bit);
#endif
    if ((flags & FontPaintFlag_Kern) != 0u)
        scan_flags |= (1u << 9);

    int32_t scan_block[5] = {0, 0, 0, 0, ' '};
    return XFont_ScanString(0, string, scan_flags,
                            &scan_x, &scan_y, scan_block,
                            length, &split_count);
}


static MyError fontswi_paint(FontHandle font,
                                      const uint8_t* string,
                                      FontPaintFlag flags,
                                      int32_t x, int32_t y,
                                      const FontPaintCoords* coordBlock,
                                      const int32_t* matrix,
                                      uint32_t length,
                                      CoreWS& ws);

static MyError fontswi_paint(_kernel_swi_regs* regs, CoreWS& ws)
{
    // R0   Font handle (if applicable)
    // R1   Pointer to string (may include control characters)
    // R2   Flags
    // R3   X
    // R4   Y
    // R5   Pointer to block (if applicable)
    // R6   Pointer to transformation matrix (if applicable)
    // R7   Length (if applicable)
    FontHandle font = regs->r[0];
    const uint8_t* string = (const uint8_t*)(uintptr_t)regs->r[1];
    FontPaintFlag flags = FontPaintFlag(regs->r[2]);
    int32_t x = (int32_t)regs->r[3];
    int32_t y = (int32_t)regs->r[4];
    const FontPaintCoords* coordBlock = (const FontPaintCoords*)(uintptr_t)regs->r[5];
    const int32_t* matrix = (const int32_t*)(uintptr_t)regs->r[6];
    uint32_t length = regs->r[7];

    return fontswi_paint(font, string, flags, x, y,
                         coordBlock, matrix, length, ws);
}

static MyError fontswi_setcolours(int32_t bg,
                                          int32_t fg,
                                          int32_t offset,
                                          CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    MyError err = nullptr;

#if !FontColourFixes
    if (bg != -1) {
        bg &= 0xF;
    }
    if (fg != -1) {
        fg &= 0xF;
    }
#endif

    int32_t lgbpp = core_job_ws->screenVars.lgbpp;
    int32_t *palette = core_job_ws->fontpalette;

    int is_256 = (lgbpp == 3);
#if Medusa
    if (!is_256 && (lgbpp == 4 || lgbpp == 5)) {
        is_256 = 1;
    }
#endif

    if (is_256) {
#if FontColourFixes
        if (fg == (int32_t)TopBit) {
            goto setcolours_offset;
        }
#else
        if (fg == -1) {
            goto setcolours_offset;
        }
#endif

        int32_t entry = palette[fg];
        if (entry == -1) {
#if FontColourFixes
            if (bg != (int32_t)TopBit) {
                err = font_bg((uint32_t)bg, ws);
            }
#else
            if (bg != -1) {
                err = font_bg((uint32_t)bg, ws);
            }
#endif
            if (!err) {
                err = font_fg((uint32_t)fg, ws);
            }
            goto setcolours_offset;
        }

        err = font_absfg((uint32_t)entry, ws);
        if (!err) {
            int32_t bg_entry = palette[16];
            err = font_absbg((uint32_t)bg_entry, ws);
        }
#if !FontColourFixes
        if (!err) {
            offset = palette[32];
        }
#endif
        goto setcolours_offset;
    }

    /* Non-256 colour mode handling. */
#if FontColourFixes
    if (bg != (int32_t)TopBit) {
#else
    if (bg != -1) {
#endif
        int32_t entry = palette[bg];
        if (entry != -1) {
            err = font_absbg((uint32_t)entry, ws);
        } else {
            err = font_bg((uint32_t)bg, ws);
        }
    }

    if (!err) {
#if FontColourFixes
        if (fg != (int32_t)TopBit) {
#else
        if (fg != -1) {
#endif
            int32_t use_offset = offset;
#if FontColourFixes
            if (use_offset == (int32_t)TopBit) {
                use_offset = core_job_ws->fontcoloffset;
            }
#else
            if (use_offset == -1) {
                use_offset = core_job_ws->fontcoloffset;
            }
#endif
            int32_t index = (fg + use_offset) & 0xF;
            int32_t entry = palette[index];
            if (entry != -1) {
                err = font_absfg((uint32_t)entry, ws);
            } else {
                err = font_fg((uint32_t)fg, ws);
            }
        }
    }

setcolours_offset:
    if (err) {
        return err;
    }

#if FontColourFixes
    if (offset != (int32_t)TopBit) {
        core_job_ws->fontcoloffset = (uint32_t)offset;
        err = font_coloffset(offset, ws);
    }
#else
    if (offset != -1) {
        core_job_ws->fontcoloffset = (uint32_t)offset;
        err = font_coloffset(offset, ws);
    }
#endif

    return err;
}

static uint32_t fontswi_setpalette_interpolate(uint32_t divisor,
                                               uint32_t bg_mult,
                                               uint32_t fg_mult,
                                               uint32_t bg_component,
                                               uint32_t fg_component) {
    uint32_t accum = bg_mult * bg_component;
    accum += fg_mult * fg_component;
    accum += divisor / 2u;
    return accum / divisor;
}

static MyError fontswi_setpalette(int32_t bg_index,
                                           int32_t fg_index,
                                           int32_t offset,
                                           uint32_t bg_rgb,
                                           uint32_t fg_rgb,
                                           CoreWS& ws)
{
    CoreJobWS *core_job_ws = ws.currentws;
    MyError err = nullptr;

    bg_index &= 0xF;
    fg_index &= 0xF;
    bg_rgb &= ~0xFFu;
    fg_rgb &= ~0xFFu;

    int32_t lgbpp = core_job_ws->screenVars.lgbpp;
    int32_t *palette = core_job_ws->fontpalette;

    if (lgbpp >= 3) {
        palette[fg_index] = (int32_t)fg_rgb;
        palette[16] = (int32_t)bg_rgb;
#if FontColourFixes
        core_job_ws->fontcoloffset = (uint32_t)offset;
        err = font_coloffset(offset, ws);
#else
        palette[32] = offset;
#endif
        return err;
    }

    palette[bg_index] = (int32_t)bg_rgb;

    int32_t steps = offset;
    if (steps < 0) {
        steps = -steps;
    }
    uint32_t divisor = (uint32_t)steps + 1u;
    uint32_t bg_mult = (uint32_t)steps;
    uint32_t fg_mult = 1u;

    int32_t index = fg_index;
    while ((int32_t)bg_mult >= 0) {
        uint32_t blue = fontswi_setpalette_interpolate(divisor, bg_mult, fg_mult,
                                                       (bg_rgb >> 24) & 0xFFu,
                                                       (fg_rgb >> 24) & 0xFFu);
        uint32_t green = fontswi_setpalette_interpolate(divisor, bg_mult, fg_mult,
                                                        (bg_rgb >> 16) & 0xFFu,
                                                        (fg_rgb >> 16) & 0xFFu);
        uint32_t red = fontswi_setpalette_interpolate(divisor, bg_mult, fg_mult,
                                                      (bg_rgb >> 8) & 0xFFu,
                                                      (fg_rgb >> 8) & 0xFFu);

        palette[index & 0xF] = (int32_t)((blue << 24) | (green << 16) | (red << 8));

        if (offset >= 0) {
            index += 1;
        } else {
            index -= 1;
        }
        fg_mult += 1u;
        if (bg_mult == 0) {
            break;
        }
        bg_mult -= 1u;
    }

    return nullptr;
}

static MyError fontswi_setfontcolours(CoreWS& ws,
                                              int32_t bg,
                                              int32_t fg,
                                              int32_t offset) {
    MyError err = checkpersistenterror(ws);
    if (err) {
        return err;
    }

    err = enableescapes(ws);
    if (!err) {
        err = vdu5_flush(ws);
    }

#if FontColourFixes
    if (!err) {
        bg &= 0xF;
        fg &= 0xF;
    }
#endif
    if (!err) {
        err = fontswi_setcolours(bg, fg, offset, ws);
    }

    {
        MyError escape_err = disableandcheckescapes(ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }
    if (err) {
        err = makepersistenterror(ws, err);
    }
    return err;
}

static MyError fontswi_setpalette_swi(CoreWS& ws,
                                              int32_t bg_index,
                                              int32_t fg_index,
                                              int32_t offset,
                                              uint32_t bg_rgb,
                                              uint32_t fg_rgb) {
    MyError err = checkpersistenterror(ws);
    if (err) {
        return err;
    }

    err = enableescapes(ws);
    if (!err) {
        err = vdu5_flush(ws);
    }
    if (!err) {
        err = fontswi_setpalette(bg_index, fg_index, offset, bg_rgb, fg_rgb, ws);
    }

    {
        MyError escape_err = disableandcheckescapes(ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }
    if (err) {
        err = makepersistenterror(ws, err);
    }
    return err;
}

static MyError fontswi_losefont(FontHandle font, CoreWS& ws)
{
    CoreJobWS *saved_ws = ws.currentws;
    uint32_t saved_handle = ws.currenthandle;

    CoreJobWS *job = ws.printjoblist;
    while (job) {
        ws.currentws = job;
        ws.currenthandle = job->jobhandle;
        MyError err = font_losefont(font, ws);
        if (err) {
            ws.currentws = saved_ws;
            ws.currenthandle = saved_handle;
            return err;
        }
        job = job->joblink;
    }

    ws.currentws = saved_ws;
    ws.currenthandle = saved_handle;
    return nullptr;
}

static MyError fontswi_paint_nextposition(CoreWS& ws,
                                                  const uint8_t *chunk,
                                                  uint32_t length)
{
    FontPaintState& fontPaint = ws.fontPaint();
    uint32_t handle = fontPaint.m_font;

    uint32_t flags = fontPaint.m_flags;
#if UCSText
    flags &= (FontPaintFlag_Reversed | FontPaintFlag_Kern |
              FontPaintFlag_Matrix | FontPaintFlag_16bit | FontPaintFlag_32bit);
#else
    flags &= (FontPaintFlag_Reversed | FontPaintFlag_Kern | FontPaintFlag_Matrix);
#endif
    flags |= (FontPaintFlag_CoordsBlk | FontPaintFlag_UseHandle | FontPaintFlag_Length);

    int32_t coordBlock[5];
    fontPaint.m_adjustments.copyTo(coordBlock);
    coordBlock[4] = -1;

    int32_t scan_x = BigNum;
    int32_t scan_y = BigNum;
    MyError err = XFont_ScanString((int32_t)handle, chunk, flags,
                                           &scan_x, &scan_y, coordBlock,
                                           length, nullptr);
    if (err) {
        return err;
    }

    fontPaint.setPaintEndOffset(scan_x, scan_y);
    return nullptr;
}

static MyError fontswi_paint_printable(CoreWS& ws,
                                                FontPaintStream& stream,
                                                bool isUtf8,
                                                uint32_t pass)
{
    FontPaintState& fontPaint = ws.fontPaint();
    const uint8_t* start = stream.current();

    fontPaint.setCurrentFlagsFromMatrix();

    uint32_t length = stream.printableLength(isUtf8);
    MyError err = nullptr;

    err = fontswi_paint_nextposition(ws, start, length);
    if (err) {
        return err;
    }

    uint32_t initflags = fontPaint.m_initialFlags;
    fontPaint.clipRuboutEndToPaintEnd(initflags);

    int32_t paint_x = fontPaint.m_paintPosition.x();
    int32_t paint_y = fontPaint.m_paintPosition.y();
    err = font_paintchunk(start, paint_x, paint_y,
                          length, pass,
                          ws);
    if (err) {
        return err;
    }

    fontPaint.finishPrintableChunk(initflags);

    stream.advance(length);
    return nullptr;
}

static MyError fontswi_paint_nocoordsblock(FontPaintState& fontPaint,
                                                    FontPaintFlag flags,
                                                    int32_t x,
                                                    CoreJobWS& jobWS)
{
    // Now we need to handle the case of their being no coordinate block.  This is
    // simply a case of converting the old style call to be a new style one, ie.
    // getting and converting the justification region into coordinate offsets
    // and then reading the four points for the rubout box and then stashing them
    // in the block in 1/72000" format.
    MyError err;

    fontPaint.clearAdjustments();

    if (!(flags & FontPaintFlag_Justify)) {
        fontPaint.setSpaceAdjustment(0);
    } else {
        // Get the justification final point
        int32_t justifyX = jobWS.oldpoint.x.raw();
        int32_t justifyY = jobWS.oldpoint.y.raw();

        if ((err = XFont_Converttopoints(&justifyX, &justifyY)) != nullptr)
            return err;

        // We now calculate the justification offsets within the line, this is quite
        // simple as we already know the number of space characters and the maximum
        // offsets within the line.

        int32_t remaining = justifyX - x - fontPaint.m_maxHorizontalOffset;
        int32_t spaceAdd = 0;

        if (fontPaint.m_spaceCount != 0) {
            int32_t absRemaining = remaining < 0 ? -remaining : remaining;
            spaceAdd = absRemaining / fontPaint.m_spaceCount;
            if (remaining < 0)
                spaceAdd = -spaceAdd;
        }

        fontPaint.setSpaceAdjustment(spaceAdd);
    }

    if (!!(flags & FontPaintFlag_Rubout)) {
        int32_t rubout_top_x = jobWS.olderpoint.x.raw();
        int32_t rubout_top_y = jobWS.olderpoint.y.raw();
        if ((err = XFont_Converttopoints(&rubout_top_x, &rubout_top_y)) != nullptr)
            return err;

        int32_t rubout_bottom_x = jobWS.oldestpoint.x.raw();
        int32_t rubout_bottom_y = jobWS.oldestpoint.y.raw();
        if ((err = XFont_Converttopoints(&rubout_bottom_x, &rubout_bottom_y)) != nullptr)
            return err;

        fontPaint.setRuboutBox(rubout_bottom_x,
                               rubout_bottom_y,
                               rubout_top_x,
                               rubout_top_y);
    }

    return nullptr;
}

static MyError fontswi_paint(FontHandle font,
                                      const uint8_t* string,
                                      FontPaintFlag flags,
                                      int32_t x, int32_t y,
                                      const FontPaintCoords* coordBlock,
                                      const int32_t* matrix,
                                      uint32_t length,
                                      CoreWS& ws)
{
    MyError err;

    CoreJobWS* jobWS = ws.currentws;
    FontPaintState& fontPaint = ws.fontPaint();
    
    if ((err = checkpersistenterror(ws)) != nullptr)
        return err;

    int32_t scan_x = BigNum;
    int32_t scan_y = BigNum;
    uint32_t split_count = 0;
    const uint8_t* string_end = nullptr;
    int32_t user_off_x = 0;
    int32_t user_off_y = 0;
    FontHandle font_handle = 0;
    uint32_t initflags = 0;

    err = enableescapes(ws);
    if (!err)
        err = vdu5_flush(ws);
    if (!err)
        err = ws.m_interceptor.change(nullptr,
                                      (Intercept)(Intercept_All & ~Intercept_Font));
    if (err)
        goto fontswi_paint_cleanup;

    if ((flags & FontPaintFlag_Mpoint) != 0) {
        int32_t px = x;
        int32_t py = y;
        err = XFont_Converttopoints(&px, &py);
        if (err) {
            goto fontswi_paint_cleanup;
        }
        x = px;
        y = py;
    }

    err = fontswi_paint_scanstring(flags, string, length,
                                   scan_x, scan_y, split_count);
    if (err)
        goto fontswi_paint_cleanup;

    fontPaint.setScanResults(scan_x, scan_y, split_count);

    if ((flags & FontPaintFlag_CoordsBlk) != 0u) {
        // A coordinate block has been specified, we must copy the relevant areas of
        // this away into our own workspace assuming that all values are in millipoints
        // as 1/256 of an OS unit sequences are not currently supported by the Font Manager.
        fontPaint.setAdjustments(coordBlock->m_adjustments);

        if ((flags & FontPaintFlag_Rubout) != 0u)
            fontPaint.setRuboutBox(coordBlock->m_ruboutBox);
    } else {
        if ((err = fontswi_paint_nocoordsblock(fontPaint, flags, x, *jobWS)) != nullptr)
            goto fontswi_paint_cleanup;
    }

    if ((flags & FontPaintFlag_Matrix) == 0u || matrix == nullptr) {
        fontPaint.setInitialMatrix(nullptr);
    } else {
        fontPaint.setInitialMatrix(matrix);
    }

    if ((flags & FontPaintFlag_Length) != 0u) {
        string_end = string + length;
    }

    user_off_x = jobWS->usersoffset.x.raw();
    user_off_y = jobWS->usersoffset.y.raw();
    err = XFont_Converttopoints(&user_off_x, &user_off_y);
    if (err) {
        goto fontswi_paint_cleanup;
    }

    font_handle = (flags & FontPaintFlag_UseHandle) != 0u ? font : 0u;
    if (font_handle == 0) {
        uint32_t r0 = 0;
        uint32_t r1 = 0;
        uint32_t r2 = 0;
        uint32_t r3 = 0;
        err = XFont_CurrentFont(r0, r1, r2, r3);
        if (err) {
            goto fontswi_paint_cleanup;
        }
        font_handle = r0;
    }

    initflags = flags & ~kBitClear;
    x -= user_off_x;
    y -= user_off_y;

    fontPaint.setInitialState(font_handle, string, initflags, x, y);
    fontPaint.offsetRuboutBox(-user_off_x, -user_off_y);

    err = font_savecolours(ws);
    if (!err) {
        uint32_t max_chars_minus1 = 0;
        uint32_t passes = 0;
        err = font_stringstart(&max_chars_minus1, &passes, ws);
        (void)max_chars_minus1;
        if (!err) {
            FontUtf8Cache utf8Cache;
            for (uint32_t pass = passes; pass > 0; --pass) {
                fontPaint.beginPass();

                err = font_passstart(pass, ws);
                if (err) {
                    break;
                }
                FontPaintStream stream(string, fontPaint.m_initialFlags, string_end);
                while (!stream.atEnd()) {
                    FontPaintStream next(stream);
                    uint32_t c = next.peekUnsigned();
                    if (c > 0x7f) {
                        err = utf8Cache.lookup(fontPaint.m_font);
                        if (err != nullptr)
                            break;
                    }

                    c = next.nextChar(utf8Cache.isUtf8());
                    if (c >= 32) {
                        if (!utf8Cache.isUtf8()) {
                            err = utf8Cache.lookup(fontPaint.m_font);
                            if (err != nullptr)
                                break;
                        }

                        err = fontswi_paint_printable(ws, stream, utf8Cache.isUtf8(), pass);
                        if (err != nullptr)
                            break;
                        continue;
                    }

                    stream = next;

                    switch (c) {
                    case FontPaintControl_End:
                    case FontPaintControl_LineFeed:
                    case FontPaintControl_CarriageReturn:
                        goto fontswi_paint_passdone;

                    case FontPaintControl_HorizontalMove:
                    case FontPaintControl_VerticalMove: {
                        int32_t delta = stream.readDelta();

                        if (c == FontPaintControl_VerticalMove) {
                            fontPaint.applyMovement(0, delta);
                        } else {
                            fontPaint.applyMovement(delta, 0);
                        }
                        break;
                    }

                    case FontPaintControl_OneColour: {
                        uint32_t colour = stream.readUnsigned();
#if FontColourFixes
                        int32_t bg = (int32_t)TopBit;
                        int32_t fg = (int32_t)TopBit;
                        int32_t offset = (int32_t)TopBit;
#else
                        int32_t bg = -1;
                        int32_t fg = -1;
                        int32_t offset = -1;
#endif
                        if (colour < 128)
                            fg = (int32_t)(colour & 0xFu);
                        else
                            bg = (int32_t)(colour & 0xFu);
                        
                        if ((err = fontswi_setcolours(bg, fg, offset, ws)) != nullptr)
                            break;

                        break;
                    }

                    case FontPaintControl_AllColours: {
                        int32_t bg = (int32_t)stream.readUnsigned();
                        int32_t fg = (int32_t)stream.readUnsigned();
                        int32_t offset = (int32_t)stream.readUnsigned();
                        bg &= 0xF;
                        fg &= 0xF;
#if FontColourFixes
                        offset = (int32_t)((int8_t)offset);
#else
                        offset &= 0xF;
#endif
                        err = fontswi_setcolours(bg, fg, offset, ws);
                        break;
                    }

                    case FontPaintControl_AbsoluteColours: {
                        uint32_t bgRgb = stream.readColour();
                        if ((err = font_absbg(bgRgb, ws)) != nullptr)
                            break;
                    
                        uint32_t fgRgb = stream.readColour();
                        if ((err = font_absfg(fgRgb, ws)) != nullptr)
                            break;

                        int32_t offset = (int32_t)stream.readUnsigned();
#if FontColourFixes
                        offset = (int32_t)((int8_t)offset);
#endif
                        jobWS->fontcoloffset = (uint32_t)offset;
                        if ((err = font_coloffset(offset, ws)) != nullptr)

                            break;
                        
                        break;
                    }

                    case FontPaintControl_Comment:
                        for (;;) {
                            uint32_t val = stream.readUnsigned();
                            if (val < 32u) {
                                break;
                            }
                        }
                        break;

                    case FontPaintControl_Underline: {
                        int32_t pos = stream.readSigned();
                        int32_t thick = stream.readUnsigned();
                        fontPaint.setUnderline(pos, thick);
                        break;
                    }

                    case FontPaintControl_SetFont: {
                        uint32_t newFont = stream.readUnsigned();
                        fontPaint.setCurrentFont(newFont);
                        break;
                    }

                    case FontPaintControl_Matrix4:
                    case FontPaintControl_Matrix6:
                        fontPaint.setCurrentMatrix(stream.readMatrix(c == FontPaintControl_Matrix6));
                        break;

                    default:
                        err = ws.messages.lookupSingle(ErrorBlock_PrintCantThisFontPaint);
                        break;
                    }

                    if (err != nullptr)
                        break;
                }

fontswi_paint_passdone:
                {
                    MyError pass_err = font_passend(pass, ws);
                    if (!err && pass_err) {
                        err = pass_err;
                    }
                }
                if (err) {
                    break;
                }
            }

            if (!err) {
                err = font_stringend(ws);
            }
        }
    }

    {
        MyError set_err = XFont_SetFont(fontPaint.m_font);
        if (set_err)
            err = set_err;
    }

fontswi_paint_cleanup:
    {
        MyError adj_err = ws.m_interceptor.change(nullptr, Intercept_All);
        if (!err && adj_err) {
            err = adj_err;
        }
    }
    {
        MyError escape_err = disableandcheckescapes(ws);
        if (!err && escape_err) {
            err = escape_err;
        }
    }
    if (err) {
        err = makepersistenterror(ws, err);
    }
    return err;
}

static MyError PDriver_FontSWI(_kernel_swi_regs* regs, void* pw)
{
    CoreWS& ws = coreWs(pw);

    if (ws.counting_pass != 0u)
        return nullptr;

    MyError err = nullptr;
    uint32_t reason = regs->r[8];

    switch (reason) {
    case FontReason_Paint:
        err = fontswi_paint(regs, ws);
        break;
    case FontReason_LoseFont:
        err = fontswi_losefont(regs->r[0], ws);
        break;
    case FontReason_SetPalette:
        err = fontswi_setpalette_swi(ws,
                                     (int32_t)regs->r[1],
                                     (int32_t)regs->r[2],
                                     (int32_t)regs->r[3],
                                     regs->r[4],
                                     regs->r[5]);
        break;
    case FontReason_SetFontColours:
        err = fontswi_setfontcolours(ws,
                                     (int32_t)regs->r[1],
                                     (int32_t)regs->r[2],
                                     (int32_t)regs->r[3]);
        break;
    default:
        err = nullptr;
        break;
    }

    if (err) {
        regs->r[0] = (uint32_t)(uintptr_t)err;
    }
    return err;
}

_kernel_oserror* PDriver_FontSWI_Handler(int number,
                                         _kernel_swi_regs* regs,
                                         void* pw)
{
    (void)number;
    return PDriver_FontSWI(regs, pw).toKernelOSError();
}
