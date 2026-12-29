#include "Core/PDriver.h"

#include "FontChunkPainter.h"

#include "Colour.h"
#include "GlobalWS.h"
#include "JobWS.h"
#include "Output.h"
#include "Private.h"
#include "PDF/FontRecord.h"

#include "Common/PrinterFontName.h"
#include "Core/Device.h"
#include "Core/Workspace.h"

#include "RLib/OS/File.h"
#include "RLibX/Utils/Debug.h"
#include "RLibX/Utils/ScopedPtr.h"

#include <string.h>

PDFFontChunkPainter::PDFFontChunkPainter(JobWS& job)
    : m_job(job)
    , m_painter(*this, job)
    , m_fontRecord(nullptr)
    , m_winAnsiFontRecord(nullptr)
    , m_fontMapper()
    , m_fontSize(Font::PointSize::fromRaw(160))
    , m_fontTransformUsed(false)
{
}

static uint32_t fontDebugByte(const uint8_t* bytes, uint32_t length, uint32_t index)
{
    if (bytes == nullptr || index >= length)
        return 0xffffffffu;

    return bytes[index];
}

static void fontDebugJobFile(const char* tag, const JobWS& job)
{
    uint32_t ptr = 0;
    MyError err = riscos::OS::args(riscos::OS::Args_ReadPtr,
                                   job.jobhandle,
                                   0,
                                   ptr);

    debugLog("PDFDBG filecheck %s handle=%d err=%08x ptr=%u",
             tag,
             job.jobhandle,
             err.errnum(),
             ptr);
}

static MyError fontOutputPDFCharLiteral(uint8_t c, Output& output)
{
    MyError err;
    if ((err = output.str('(')) != nullptr)
        return err;

    if (c < ' ' || c >= 126) {
        if ((err = output.str('\\')) != nullptr)
            return err;
        if ((err = output.str('0' + (c >> 6))) != nullptr)
            return err;
        if ((err = output.str('0' + ((c >> 3) & 0x7))) != nullptr)
            return err;
        if ((err = output.str('0' + (c & 0x7))) != nullptr)
            return err;
    } else {
        if (c == '\\' || c == '(' || c == ')') {
            if ((err = output.str('\\')) != nullptr)
                return err;
        }
        if ((err = output.str(c)) != nullptr)
            return err;
    }

    return output.str(')');
}

static uint32_t fontCodeunitBytes(uint32_t flags)
{
#if UCSText
    uint32_t width = flags & (Font::PaintFlag_16bit | Font::PaintFlag_32bit);
    if (width == Font::PaintFlag_32bit)
        return 4;
    if (width == Font::PaintFlag_16bit)
        return 2;
#else
    (void)flags;
#endif
    return 1;
}

static bool fontCodeunitIsSpace(const uint8_t* text, uint32_t unitBytes)
{
    if (unitBytes == 0 || text[0] != ' ')
        return false;

    for (uint32_t i = 1; i < unitBytes; ++i) {
        if (text[i] != 0)
            return false;
    }

    return true;
}

static MyError fontOutputGlyphTJ(const uint8_t* glyph,
                                 uint32_t glyphLength,
                                 Output& output)
{
    if (glyphLength == 1) {
        MyError err = fontOutputPDFCharLiteral(glyph[0], output);
        if (err)
            return err;

        return output.str(" Tj\n");
    }

    MyError err = output_PSstring(glyph, glyphLength, output);
    if (err)
        return err;

    return output.str("Tj\n");
}

static MyError fontOutputFixed16Space(int32_t raw, Output& output)
{
    MyError err = output.writeReal(raw, 65536);
    if (err)
        return err;

    return output.str(' ');
}

static int32_t fontMulFixed16(int32_t lhs, int32_t rhs)
{
    return (int32_t)(((int64_t)lhs * (int64_t)rhs) >> 16);
}

static MyError fontOutputTextMatrixRaw(int32_t a,
                                       int32_t b,
                                       int32_t c,
                                       int32_t d,
                                       Font::Point position,
                                       Output& output)
{
    MyError err = fontOutputFixed16Space(a, output);
    if (err)
        return err;
    if ((err = fontOutputFixed16Space(b, output)) != nullptr)
        return err;
    if ((err = fontOutputFixed16Space(c, output)) != nullptr)
        return err;
    if ((err = fontOutputFixed16Space(d, output)) != nullptr)
        return err;
    if ((err = output.numSpace(position.x)) != nullptr)
        return err;
    if ((err = output.numSpace(position.y)) != nullptr)
        return err;

    return output.str("Tm\n");
}

static MyError fontOutputIdentityTextMatrix(Font::Point position,
                                            Output& output)
{
    return fontOutputTextMatrixRaw(65536, 0, 0, 65536, position, output);
}

static MyError fontOutputTextMatrix(const Font::PaintTransform& matrix,
                                    Font::Point position,
                                    Output& output)
{
    return fontOutputTextMatrixRaw(matrix.a.raw(),
                                   matrix.b.raw(),
                                   matrix.c.raw(),
                                   matrix.d.raw(),
                                   position,
                                   output);
}

static Font::Offset fontTransformOffset(const Font::FindTransform& transform,
                                        Font::PointSize fontSize)
{
    return Font::Offset(OS::Millipoint((int32_t)(((int64_t)fontSize.raw() * transform.e()) / 16)),
                        OS::Millipoint((int32_t)(((int64_t)fontSize.raw() * transform.f()) / 16)));
}

static Font::Offset fontMatrixTransformOffset(const Font::PaintTransform& matrix,
                                              const Font::FindTransform& transform,
                                              Font::PointSize fontSize)
{
    return fontTransformOffset(transform, fontSize).transformBy(matrix);
}

static MyError fontOutputTransformedTextMatrix(const Font::PaintTransform& matrix,
                                               const Font::FindTransform& fontTransform,
                                               Font::PointSize fontSize,
                                               Font::Point position,
                                               Output& output)
{
    int32_t a = fontMulFixed16(matrix.a.raw(), fontTransform.a.raw()) +
                fontMulFixed16(matrix.c.raw(), fontTransform.b.raw());
    int32_t b = fontMulFixed16(matrix.b.raw(), fontTransform.a.raw()) +
                fontMulFixed16(matrix.d.raw(), fontTransform.b.raw());
    int32_t c = fontMulFixed16(matrix.a.raw(), fontTransform.c.raw()) +
                fontMulFixed16(matrix.c.raw(), fontTransform.d.raw());
    int32_t d = fontMulFixed16(matrix.b.raw(), fontTransform.c.raw()) +
                fontMulFixed16(matrix.d.raw(), fontTransform.d.raw());

    Font::Point transformedPosition =
        position + fontMatrixTransformOffset(matrix, fontTransform, fontSize);

    return fontOutputTextMatrixRaw(a, b, c, d, transformedPosition, output);
}

static MyError fontOutputTransformedIdentityTextMatrix(const Font::FindTransform& fontTransform,
                                                       Font::PointSize fontSize,
                                                       Font::Point position,
                                                       Output& output)
{
    Font::Point transformedPosition =
        position + fontTransformOffset(fontTransform, fontSize);

    return fontOutputTextMatrixRaw(fontTransform.a.raw(),
                                   fontTransform.b.raw(),
                                   fontTransform.c.raw(),
                                   fontTransform.d.raw(),
                                   transformedPosition,
                                   output);
}

static MyError fontMakeReversedUnits(const uint8_t* chunk,
                                     uint32_t length,
                                     uint32_t unitBytes,
                                     uint8_t** reversedOut)
{
    *reversedOut = nullptr;
    if (chunk == nullptr || length == 0)
        return nullptr;

    ScopedPtr<uint8_t> block;
    if (!block.allocate(length))
        return MyError::OOM();

    uint8_t* dst = block.get();
    uint32_t units = length / unitBytes;
    for (uint32_t i = 0; i < units; ++i) {
        const uint8_t* src = chunk + ((units - 1 - i) * unitBytes);
        memcpy(dst + (i * unitBytes), src, unitBytes);
    }

    *reversedOut = block.release();
    return nullptr;
}

static MyError fontScanStringPrefix(FontHandle font,
                                    const uint8_t* text,
                                    uint32_t length,
                                    uint32_t paintFlags,
                                    Font::Offset spaceAdd,
                                    Font::Offset charAdd,
                                    Font::Offset& offset)
{
    Font::ScanStringFlag scanFlags = Font::ScanStringFlag_Length |
                                     Font::ScanStringFlag_UseHandle;
    if ((paintFlags & Font::PaintFlag_Kern) != 0)
        scanFlags = scanFlags | Font::ScanStringFlag_Kern;
    if ((paintFlags & Font::PaintFlag_Matrix) != 0)
        scanFlags = scanFlags | Font::ScanStringFlag_Matrix;
#if UCSText
    if ((paintFlags & Font::PaintFlag_16bit) != 0)
        scanFlags = scanFlags | Font::ScanStringFlag_16bit;
    if ((paintFlags & Font::PaintFlag_32bit) != 0)
        scanFlags = scanFlags | Font::ScanStringFlag_32bit;
#endif

    Font::ScanStringBlock coordBlock;
    coordBlock.space = Font::Offset(0, 0);
    coordBlock.letter = Font::Offset(0, 0);
    coordBlock.split = -1;

    MyError err = Font::scanString(font, text, length, scanFlags, coordBlock, offset);
    if (err)
        return err;

    if (spaceAdd.dx == 0 && spaceAdd.dy == 0 &&
        charAdd.dx == 0 && charAdd.dy == 0)
        return nullptr;

    uint32_t unitBytes = fontCodeunitBytes(paintFlags);
    if (unitBytes == 0 || (length % unitBytes) != 0)
        unitBytes = 1;

    uint32_t unitCount = length / unitBytes;
    for (uint32_t i = 0; i < unitCount; ++i) {
        offset += charAdd;
        if (fontCodeunitIsSpace(text + (i * unitBytes), unitBytes))
            offset += spaceAdd;
    }

    return nullptr;
}

static MyError fontDrawUnderline(Output& output,
                                 uint32_t flags,
                                 int32_t startX,
                                 int32_t startY,
                                 int32_t endX,
                                 int32_t endY,
                                 int32_t ulposSigned,
                                 int32_t ulthick,
                                 JobWS& job)
{
    const FontPaintState& fontPaint = CoreWS::instance().fontPaint();
    if (ulthick == 0)
        return nullptr;

    int32_t sx = startX;
    int32_t sy = startY;
    int32_t ex = endX;
    int32_t ey = endY;

    if ((flags & Font::PaintFlag_Matrix) != 0) {
        const Font::PaintTransform& m = fontPaint.m_matrix;
        int32_t offx = (int32_t)(((int64_t)m.c.raw() * ulposSigned) >> 16);
        int32_t offy = (int32_t)(((int64_t)m.d.raw() * ulposSigned) >> 16);
        sx += offx;
        sy += offy;
        ex += offx;
        ey += offy;
    } else {
        sy += ulposSigned;
        ey += ulposSigned;
    }

    if (sx == ex && sy == ey)
        return nullptr;

    int32_t lineWidth = (ulthick < 0) ? -ulthick : ulthick;
    if (lineWidth == 0)
        return nullptr;

    MyError err = job.gc().save();
    if (err)
        return err;

    if ((err = output.writeCoordSpace(OS::Millipoint(lineWidth))) != nullptr)
        return err;
    if ((err = output.str("w\n")) != nullptr)
        return err;

    if ((err = output.writeCoordSpace(OS::Millipoint(sx))) != nullptr)
        return err;
    if ((err = output.writeCoordSpace(OS::Millipoint(sy))) != nullptr)
        return err;
    if ((err = output.str("m\n")) != nullptr)
        return err;

    if ((err = output.writeCoordSpace(OS::Millipoint(ex))) != nullptr)
        return err;
    if ((err = output.writeCoordSpace(OS::Millipoint(ey))) != nullptr)
        return err;
    if ((err = output.str("l\nS\n")) != nullptr)
        return err;

    return job.gc().restore();
}

void PDFFontChunkPainter::resetCurrentFont()
{
#if PDFTextSpeedUps
    m_job.gc().current().m_font = 0xffffffffu;
#else
    m_currentPDFFont = 0xffffffffu;
#endif
    m_fontRecord = nullptr;
    m_winAnsiFontRecord = nullptr;
    m_fontMapper.reset();
    m_fontTransformUsed = false;
    m_fontTransform = Font::FindTransform::identity();
}

bool PDFFontChunkPainter::changeFont(FontHandle font)
{
#if PDFTextSpeedUps
    GraphicsContext::State& ctx(m_job.gc().current());
    debugLog("PDFDBG changeFont current=%u requested=%u",
             ctx.m_font,
             font);
    if (ctx.m_font == font)
        return false;

    ctx.m_font = font;
    debugLog("PDFDBG changeFont changed requested=%u", font);
    return true;
#else
    debugLog("PDFDBG changeFont current=%u requested=%u",
             m_currentPDFFont,
             font);
    if (m_currentPDFFont == font)
        return false;

    m_currentPDFFont = font;
    debugLog("PDFDBG changeFont changed requested=%u", font);
    return true;
#endif
}

MyError PDFFontChunkPainter::selectFont(FontHandle font, const Font::ReadDefn& defn)
{
    static uint32_t selectDepth = 0;
    ++selectDepth;
    debugLog("PDFDBG selectFont enter depth=%u font=%u",
             selectDepth,
             font);
    fontDebugJobFile("select-enter", m_job);

    Utils::String resolution = m_job.fontHandleNameCache().resolveForHandlePDF(font,
                                                                              defn.getIdentifier(),
                                                                            FontNameEntry::Word(PDriverMiscOp_PS_Font),
                                                                            FontNameEntry::Word(PDriverMiscOp_PS_DF));
    debugLog("PDFDBG selectFont resolved depth=%u font=%u name=%s",
             selectDepth,
             font,
             resolution.c_str());

    MyError err = nullptr;
    m_fontRecord = nullptr;
    m_winAnsiFontRecord = nullptr;
    AcornFont::SimpleEncoding simpleEncoding =
        AcornFont::simpleEncodingForIdentifier(defn.getIdentifier());
    m_fontTransformUsed = false;
    m_fontTransform = Font::FindTransform::identity();
    Font::FindTransform identifierMatrix;
    bool identifierTransformUsed = defn.getIdentifier().parseMatrix(identifierMatrix);

    debugLog("PDFDBG selectFont mapper begin depth=%u font=%u simpleEncoding=%u",
             selectDepth,
             font,
             (uint32_t)simpleEncoding);
    fontDebugJobFile("mapper-before", m_job);
    err = m_fontMapper.selectFont(m_job.m_pdfDocument,
                                   font,
                                   defn.getIdentifier(),
                                   simpleEncoding,
                                   m_fontTransform,
                                   m_fontTransformUsed);
    fontDebugJobFile("mapper-after", m_job);
    debugLog("PDFDBG selectFont mapper end depth=%u font=%u err=%p loaded=%u",
             selectDepth,
             font,
             err.header(),
             (uint32_t)m_fontMapper.loaded());
    if (err) {
        --selectDepth;
        return err;
    }

    debugLog("PDFTEXT select marker=20260518 font=%u mapperLoaded=%u simpleEncoding=%u",
             font,
             (uint32_t)m_fontMapper.loaded(),
             (uint32_t)simpleEncoding);

    if (!m_fontMapper.loaded()) {
        err = m_job.m_pdfDocument.registerFont(resolution,
                                               PDF::FontEncoding_BuiltIn,
                                               m_fontRecord);
        if (err) {
            --selectDepth;
            return err;
        }
    }

    if (!m_fontMapper.loaded() &&
        simpleEncoding != AcornFont::SimpleEncoding_None &&
        simpleEncoding != AcornFont::SimpleEncoding_UTF8) {
        err = m_job.m_pdfDocument.registerFont(resolution,
                                               PDF::FontEncoding_WinAnsi,
                                               m_winAnsiFontRecord);
        if (err) {
            --selectDepth;
            return err;
        }
    }

    if (identifierTransformUsed) {
        m_fontTransform.append(identifierMatrix);
        m_fontTransformUsed = !m_fontTransform.isIdentity();
    }

    m_fontSize = defn.pointsY();

    if (defn.pointsY() != defn.pointsX()) {
        // FIXME: Do we need to set/modify the font transform here, if the
        // two point sizes don't match.
    }

    debugLog("PDFDBG selectFont leave depth=%u font=%u fontRecord=%p winAnsi=%p transform=%u size=%d",
             selectDepth,
             font,
             m_fontRecord,
             m_winAnsiFontRecord,
             (uint32_t)m_fontTransformUsed,
             m_fontSize.raw());
    fontDebugJobFile("select-leave", m_job);
    --selectDepth;
    return nullptr;
}

MyError PDFFontChunkPainter::fillRect(const Font::Rect& rect, uint32_t bbGGRR00)
{
    MyError err;
    Output& output(m_job.output());

    if ((err = colour_setrealrgb(bbGGRR00, m_job)) != nullptr)
        return err;
#if PSCoordSpeedUps
    if ((err = colour_ensure(m_job)) != nullptr)
        return err;
#endif

    OS::Millipoint width = rect.x1 - rect.x0;
    OS::Millipoint height = rect.y1 - rect.y0;
    if (width <= 0 || height <= 0)
        return nullptr;

    if ((err = output.num(rect.x0)) != nullptr)
        return err;
    if ((err = output.num(rect.y0)) != nullptr)
        return err;
    if ((err = output.num(width)) != nullptr)
        return err;
    if ((err = output.num(height)) != nullptr)
        return err;

    return output.str("re\nf\n");
}

MyError PDFFontChunkPainter::paintText(const FontChunkPaint& paint, uint32_t bbGGRR00)
{
    static uint32_t paintLogCount = 0;
    if (paintLogCount < 256) {
        debugLog("PDFDBG paintText enter idx=%u fontRecord=%p mapperLoaded=%u len=%u passColour=%08x",
                 paintLogCount,
                 m_fontRecord,
                 (uint32_t)m_fontMapper.loaded(),
                 (uint32_t)paint.length(),
                 bbGGRR00);
        ++paintLogCount;
    }

    if (m_fontRecord == nullptr && !m_fontMapper.loaded())
        return nullptr;

    MyError err = nullptr;
    Output& output(m_job.output());
    const FontPaintState& fontPaint = paint.state();
    const uint8_t* chunk = paint.chunk();
    uint32_t length = (uint32_t)paint.length();

    if (length == 0)
        return nullptr;

    uint32_t flags = fontPaint.m_flags;

    debugLog("PDFDBG paintText colour_setrealrgb begin handle=%d colour=%08x current=%08x",
             m_job.jobhandle,
             bbGGRR00,
             m_job.gc().current().m_colour);
    if ((err = colour_setrealrgb(bbGGRR00, m_job)) != nullptr)
        return err;
    debugLog("PDFDBG paintText colour_setrealrgb ok handle=%d realcolour=%08x current=%08x",
             m_job.jobhandle,
             m_job.realcolour,
             m_job.gc().current().m_colour);
#if PSCoordSpeedUps
    debugLog("PDFDBG paintText colour_ensure begin handle=%d realcolour=%08x current=%08x",
             m_job.jobhandle,
             m_job.realcolour,
             m_job.gc().current().m_colour);
    if ((err = colour_ensure(m_job)) != nullptr)
        return err;
    debugLog("PDFDBG paintText colour_ensure ok handle=%d current=%08x",
             m_job.jobhandle,
             m_job.gc().current().m_colour);
#endif

    // `font_paintchunk_reversed` starts at the end of the string for reversed text.
    Font::Point start = paint.position();
    Font::Point end = fontPaint.m_paintEndPosition;
    if ((flags & Font::PaintFlag_Reversed) != 0) {
        start = fontPaint.m_paintEndPosition;
        end = paint.position();
    }

    Font::Offset spaceAdd = fontPaint.m_adjustments.m_spaceAdd;
    Font::Offset charAdd = fontPaint.m_adjustments.m_charAdd;

    int32_t ulposSigned = (int32_t)((int8_t)fontPaint.m_underlinePosition.raw());
    int32_t ulthick = fontPaint.m_underlineThickness.raw();

    bool needsPositioning = false;

    (void)spaceAdd;
    (void)charAdd;

    uint32_t codeunitBytes = fontCodeunitBytes(flags);
    if (codeunitBytes == 0 || (length % codeunitBytes) != 0)
        codeunitBytes = 1;
    uint32_t codeunitCount = length / codeunitBytes;
    if (codeunitCount == 0) {
        codeunitBytes = 1;
        codeunitCount = length;
    }

    const uint8_t* renderChunk = chunk;
    ScopedPtr<uint8_t> renderAlloc;
    PDFText::PreparedRun textRun;

    if ((flags & Font::PaintFlag_Reversed) != 0 &&
        codeunitCount > 1 &&
        (needsPositioning || codeunitBytes > 1))
    {
        uint8_t* reversed = nullptr;
        if ((err = fontMakeReversedUnits(chunk, length, codeunitBytes, &reversed)) != nullptr)
            return err;
        renderAlloc.reset(reversed);
        renderChunk = renderAlloc.get();
    }

    debugLog("PDFDBG paintText prepare begin font=%u flags=%08x len=%u codeunitBytes=%u needs=%u",
             fontPaint.m_font,
             flags,
             length,
             codeunitBytes,
             (uint32_t)needsPositioning);
    err = m_fontMapper.prepareTextRun(renderChunk,
                                      length,
                                      codeunitBytes,
                                      needsPositioning != 0,
                                      (flags & Font::PaintFlag_Reversed) != 0 &&
                                          renderAlloc.get() == nullptr,
                                      m_fontRecord,
                                      m_winAnsiFontRecord,
                                      textRun);
    debugLog("PDFDBG paintText prepare end font=%u err=%p runFont=%p runLen=%u",
             fontPaint.m_font,
             err.header(),
             textRun.fontRecord(),
             textRun.length());
    if (err)
        return err;

    static uint32_t textRunLogCount = 0;
    if (textRunLogCount < 128) {
        uint32_t baseResource = m_fontRecord == nullptr ? 0 : m_fontRecord->resourceId();
        uint32_t runResource = textRun.fontRecord() == nullptr ? 0 : textRun.fontRecord()->resourceId();
        debugLog("PDFTEXT run marker=20260518 idx=%u len=%u codeunitBytes=%u needs=%u runLen=%u runCodeunitBytes=%u same=%u baseF=%u runF=%u src=%02x %02x %02x %02x out=%02x %02x %02x %02x",
                 textRunLogCount,
                 length,
                 codeunitBytes,
                 (uint32_t)needsPositioning,
                 textRun.length(),
                 textRun.codeunitBytes(),
                 (uint32_t)(textRun.text() == renderChunk),
                 baseResource,
                 runResource,
                 fontDebugByte(renderChunk, length, 0),
                 fontDebugByte(renderChunk, length, 1),
                 fontDebugByte(renderChunk, length, 2),
                 fontDebugByte(renderChunk, length, 3),
                 fontDebugByte(textRun.text(), textRun.length(), 0),
                 fontDebugByte(textRun.text(), textRun.length(), 1),
                 fontDebugByte(textRun.text(), textRun.length(), 2),
                 fontDebugByte(textRun.text(), textRun.length(), 3));
        ++textRunLogCount;
    }

    if (textRun.fontRecord() == nullptr)
        return nullptr;

    if ((err = output.str("BT\n/F")) != nullptr)
        return err;
    if ((err = output.num(textRun.fontRecord()->resourceId())) != nullptr)
        return err;
    if ((err = output.str(' ')) != nullptr)
        return err;


    // The PostScript driver passes Font::PointSize as its raw 1/16 OS-unit
    // value to Fn (defined in the Prologue). Fn converts that to Font Manager
    // millipoints by dividing by 0.016, i.e. raw * 1000 / 16. The surrounding
    // text-coordinate transform then divides by the current Font Manager
    // scale factor (normally 400).

    // PDF has no Fn helper, and ensure_textcoords() applies the same reciprocal
    // text-coordinate scale with a cm, so Tf must be pre-scaled to leave the same
    // apparent size after that cm:
    //
    //     raw * 1000 / 16 * coordscaleY / 400
    //   = raw * coordscaleY * 5 / 32
    if ((err = output.writeReal(m_fontSize.raw() * 5 * m_job.gc().fontScaleY(), 32)) != nullptr)
        return err;
    if ((err = output.str(" Tf\n")) != nullptr)
        return err;

    if (!needsPositioning) {
        if ((flags & Font::PaintFlag_Matrix) != 0) {
            const Font::PaintTransform& m = fontPaint.m_matrix;
            Font::Point t = start + m.translation();
            if (m_fontTransformUsed)
                err = fontOutputTransformedTextMatrix(m,
                                                      m_fontTransform,
                                                      m_fontSize,
                                                      t,
                                                      output);
            else
                err = fontOutputTextMatrix(m, t, output);
        } else {
            if (m_fontTransformUsed)
                err = fontOutputTransformedIdentityTextMatrix(m_fontTransform,
                                                             m_fontSize,
                                                             start,
                                                             output);
            else
                err = fontOutputIdentityTextMatrix(start, output);
        }
        if (err)
            return err;

        if ((flags & Font::PaintFlag_Reversed) != 0) {
            if (renderAlloc.get() != nullptr) {
                err = output_PSstring(textRun.text(), textRun.length(), output);
            } else {
                if (textRun.codeunitBytes() == 1)
                    err = output_PSstringBackwards(textRun.text(), textRun.length(), output);
                else
                    err = output_PSstring(textRun.text(), textRun.length(), output);
            }
        } else {
            err = output_PSstring(textRun.text(), textRun.length(), output);
        }
        if (err)
            return err;

        if ((err = output.str("Tj\n")) != nullptr)
            return err;
    } else {
        for (uint32_t i = 0; i < codeunitCount; ++i) {
            Font::Offset offset(0, 0);

            if (i != 0) {
                uint32_t prefixLength = i * codeunitBytes;
                err = fontScanStringPrefix(fontPaint.m_font,
                                           renderChunk,
                                           prefixLength,
                                           flags,
                                           spaceAdd,
                                           charAdd,
                                           offset);
                if (err)
                    return err;
            }

            Font::Point glyphPos = start + offset;

            if (!!(flags & Font::PaintFlag_Matrix)) {
                // Font_Paint was called with a transform.
                const Font::PaintTransform& m = fontPaint.m_matrix;

                Font::Point t = glyphPos + m.translation();
                if (m_fontTransformUsed)
                    err = fontOutputTransformedTextMatrix(m,
                                                          m_fontTransform,
                                                          m_fontSize,
                                                          t,
                                                          output);
                else
                    err = fontOutputTextMatrix(m, t, output);
            } else {
                if (m_fontTransformUsed)
                    err = fontOutputTransformedIdentityTextMatrix(m_fontTransform,
                                                                 m_fontSize,
                                                                 glyphPos,
                                                                 output);
                else
                    err = fontOutputIdentityTextMatrix(glyphPos, output);
            }
            if (err)
                return err;

            const uint8_t* glyph = textRun.text() + (i * textRun.codeunitBytes());
            static uint32_t positionedGlyphLogCount = 0;
            if (positionedGlyphLogCount < 128) {
                uint32_t sourceOffset = i * codeunitBytes;
                uint32_t outputOffset = i * textRun.codeunitBytes();
                debugLog("PDFTEXT positioned marker=20260518 idx=%u glyph=%u srcOffset=%u outOffset=%u source=%02x %02x %02x %02x output=%02x %02x %02x %02x",
                         positionedGlyphLogCount,
                         i,
                         sourceOffset,
                         outputOffset,
                         fontDebugByte(renderChunk, length, sourceOffset),
                         fontDebugByte(renderChunk, length, sourceOffset + 1),
                         fontDebugByte(renderChunk, length, sourceOffset + 2),
                         fontDebugByte(renderChunk, length, sourceOffset + 3),
                         fontDebugByte(textRun.text(), textRun.length(), outputOffset),
                         fontDebugByte(textRun.text(), textRun.length(), outputOffset + 1),
                         fontDebugByte(textRun.text(), textRun.length(), outputOffset + 2),
                         fontDebugByte(textRun.text(), textRun.length(), outputOffset + 3));
                ++positionedGlyphLogCount;
            }
            if ((err = fontOutputGlyphTJ(glyph, textRun.codeunitBytes(), output)) != nullptr)
                return err;
        }
    }

    if ((err = output.str("ET\n")) != nullptr)
        return err;

    if (ulthick != 0) {
        err = fontDrawUnderline(output,
                                flags,
                                start.x.raw(),
                                start.y.raw(),
                                end.x.raw(),
                                end.y.raw(),
                                ulposSigned,
                                ulthick,
                                m_job);
        if (err)
            return err;
    }

    return nullptr;
}
