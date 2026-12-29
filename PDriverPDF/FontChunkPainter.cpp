#include "Core/PDriver.h"

#include "FontChunkPainter.h"

#include "Colour.h"
#include "GlobalWS.h"
#include "JobWS.h"
#include "Output.h"
#include "Private.h"
#include "PDF/FontRecord.h"
#include "PDFText/TextCodec.h"

#include "Common/PrinterFontName.h"
#include "Core/Device.h"
#include "Core/Workspace.h"

#include "RLib/OS/File.h"
#include "RLibX/Utils/Debug.h"
#include "RLibX/Utils/ScopedPtr.h"

#include <limits.h>
#include <string.h>

PDFFontChunkPainter::PDFFontChunkPainter(JobWS& job)
    : m_job(job)
    , m_painter(*this, job)
    , m_fontRecord(nullptr)
    , m_winAnsiFontRecord(nullptr)
    , m_fontMapper()
    , m_fontSize(Font::PointSize::fromRaw(160))
    , m_fontSizeX(Font::PointSize::fromRaw(160))
    , m_fontTransformUsed(false)
{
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

static MyError fontOutputFixed16Space(int32_t raw, Output& output)
{
    MyError err = output.writeReal(raw, 65536);
    if (err)
        return err;

    return output.str(' ');
}

static MyError fontOutputTextMatrix(const Geometry::LinearTransform& matrix,
                                    Font::Point position,
                                    Output& output)
{
    MyError err = fontOutputFixed16Space(matrix.a.raw(), output);
    if (err)
        return err;
    if ((err = fontOutputFixed16Space(matrix.b.raw(), output)) != nullptr)
        return err;
    if ((err = fontOutputFixed16Space(matrix.c.raw(), output)) != nullptr)
        return err;
    if ((err = fontOutputFixed16Space(matrix.d.raw(), output)) != nullptr)
        return err;
    if ((err = output.numSpace(position.x)) != nullptr)
        return err;
    if ((err = output.numSpace(position.y)) != nullptr)
        return err;

    return output.str("Tm\n");
}

static Font::Offset fontTransformOffset(const Font::FindTransform& transform,
                                        Font::PointSize fontSize)
{
    return Font::Offset(OS::Millipoint((int32_t)(((int64_t)fontSize.raw() * transform.e()) / 16)),
                        OS::Millipoint((int32_t)(((int64_t)fontSize.raw() * transform.f()) / 16)));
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

static uint32_t cidGlyphIndex(const PDFText::PreparedRun& run, uint32_t index)
{
    const uint8_t* code = run.text() + index * 2;
    return ((uint32_t(code[0]) << 8) | code[1]) - 1;
}

static MyError positionCIDRun(const FontChunkPaint& paint,
                              const PDFText::PreparedRun& run,
                              const PDFText::FontMapper& mapper,
                              uint32_t codeunitBytes,
                              const Geometry::LinearTransform& matrix,
                              int32_t sizeX, int32_t sizeY,
                              bool kern, ScopedPtr<Font::Offset>& positions)
{
    uint32_t count = run.length() / 2;
    if (!positions.allocate(count))
        return MyError::OOM();

    const FontPaintState& state = paint.state();
    const PDFFont::CIDSubset& subset = ((PDF::CIDType0CFontRecord*)run.fontRecord())->subset();
    const AcornFont::Metrics& metrics = mapper.metrics();
    ScopedPtr<bool> spaces;
    if (state.m_adjustments.m_spaceAdd.dx != 0 || state.m_adjustments.m_spaceAdd.dy != 0) {
        if (!spaces.allocate(count))
            return MyError::OOM();

        PDFText::TextReader reader(paint.chunk(), paint.length(), codeunitBytes,
                                   mapper.encodingMap());
        bool reverse = (state.m_flags & Font::PaintFlag_Reversed) != 0;
        for (uint32_t i = 0; i < count; ++i) {
            PDFText::DecodedCodepoint codepoint;
            spaces[reverse ? count - 1 - i : i] = reader.next(codepoint) &&
                                                  codepoint.character == ' ';
        }
    }

    positions[0] = Font::Offset(0, 0);
    int64_t designX = 0;
    int64_t designY = 0;
    Font::Offset spacing(0, 0);
    uint32_t index = cidGlyphIndex(run, 0);
    for (uint32_t i = 0; i + 1 < count; ++i) {
        uint32_t left = subset.sourceGlyphAt(index);
        designX += subset.widthAt(index);
        designY += metrics.heightForCode(left);
        index = cidGlyphIndex(run, i + 1);
        if (kern) {
            Geometry::Offset<int32_t> pair = metrics.kernForPair(left, subset.sourceGlyphAt(index));
            designX += pair.dx;
            designY += pair.dy;
        }

        // Font Manager adds spacing in output coordinates, after transforming
        // the scaled metrics. Keep cumulative design units until conversion.
        spacing += state.m_adjustments.m_charAdd;
        if (spaces.get() != nullptr && spaces[i])
            spacing += state.m_adjustments.m_spaceAdd;
        int32_t x = int32_t(designX * sizeX / 32000);
        int32_t y = int32_t(designY * sizeY / 32000);
        Font::Offset offset(x, y);
        positions[i + 1] = offset.transformBy(matrix) + spacing;
    }
    return nullptr;
}

// Return the offset along the PDF text axis in thousandths of a TJ unit.
// An advance off that axis requires a new text matrix.
static bool fontTextOffset(const Font::Offset& offset,
                           const Geometry::LinearTransform& matrix,
                           int32_t fontSizeNumerator, int32_t& result)
{
    int64_t a = matrix.a.raw();
    int64_t b = matrix.b.raw();
    int64_t absA = a < 0 ? -a : a;
    int64_t absB = b < 0 ? -b : b;
    int64_t axis = absA >= absB ? a : b;
    int64_t absAxis = absA >= absB ? absA : absB;
    int64_t cross = int64_t(offset.dx.raw()) * b - int64_t(offset.dy.raw()) * a;
    if (axis == 0 || fontSizeNumerator <= 0 || cross > 2 * absAxis || cross < -2 * absAxis)
        return false;

    int64_t along = absA >= absB ? offset.dx.raw() : offset.dy.raw();
    // Tf is fontSizeNumerator / 32. Keep the product and remainder in 64 bits.
    int64_t numerator = along * (65536 * 32LL * 1000) / axis;
    int64_t units = numerator / fontSizeNumerator;
    if (units < INT_MIN / 1000 || units > INT_MAX / 1000)
        return false;
    int64_t scaled = units * 1000 +
                     (numerator % fontSizeNumerator) * 1000 / fontSizeNumerator;
    if (scaled < INT_MIN || scaled > INT_MAX)
        return false;
    result = (int32_t)scaled;
    return true;
}

static MyError outputCIDText(const PDFText::PreparedRun& run, const Font::Offset* positions,
                             const AcornFont::Metrics& metrics,
                             const Geometry::LinearTransform& matrix, Font::Point origin,
                             int32_t fontSizeNumerator, Output& output)
{
    const PDFFont::CIDSubset& subset = ((PDF::CIDType0CFontRecord*)run.fontRecord())->subset();
    uint32_t count = run.length() / 2;
    uint32_t first = 0;
    uint32_t matrixStart = 0;
    int64_t previous = 0;
    // Avoid splitting a string for millipoint rounding noise. Compare against
    // the running PDF position so these skipped adjustments cannot accumulate.
    int32_t tolerance = fontSizeNumerator > 0 ? 32000000 / fontSizeNumerator : 0;
    MyError err = output.str('[');
    if (err)
        return err;

    for (uint32_t i = 0; i + 1 < count; ++i) {
        uint32_t index = cidGlyphIndex(run, i);
        bool inlineOffset = true;
        int64_t adjustment;
        if (positions == nullptr) {
            // A horizontal pair is already in TJ units. The PDF text matrix
            // applies the same scale and transform to both the glyph and kern.
            uint32_t left = subset.sourceGlyphAt(index);
            uint32_t right = subset.sourceGlyphAt(cidGlyphIndex(run, i + 1));
            adjustment = -metrics.kernForPair(left, right).dx * 1000;
            if (adjustment == 0)
                continue;
        } else {
            int32_t next;
            inlineOffset = fontTextOffset(positions[i + 1] - positions[matrixStart],
                                          matrix, fontSizeNumerator, next);
            adjustment = inlineOffset ? previous + int64_t(subset.widthAt(index)) * 1000 - next : 0;
            inlineOffset = inlineOffset && adjustment >= INT_MIN && adjustment <= INT_MAX;
            if (inlineOffset) {
                if (adjustment >= -tolerance && adjustment <= tolerance) {
                    previous = next + adjustment;
                    continue;
                }
                previous = next;
            }
        }

        if ((err = output_PSstring(run.text() + 2 * first, 2 * (i + 1 - first), output)) != nullptr)
            return err;
        first = i + 1;

        if (inlineOffset) {
            if ((err = output.writeReal((int32_t)adjustment, 1000)) != nullptr)
                return err;
            if ((err = output.str(' ')) != nullptr)
                return err;
        } else {
            if ((err = output.str("] TJ\n")) != nullptr)
                return err;
            if ((err = fontOutputTextMatrix(matrix, origin + positions[first], output)) != nullptr)
                return err;
            if ((err = output.str('[')) != nullptr)
                return err;
            matrixStart = first;
            previous = 0;
        }
    }

    if ((err = output_PSstring(run.text() + 2 * first, 2 * (count - first), output)) != nullptr)
        return err;
    return output.str("] TJ\n");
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
    m_fontSizeX = defn.pointsX();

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

    int32_t ulposSigned = (int32_t)((int8_t)fontPaint.m_underlinePosition.raw());
    uint32_t ulthick = fontPaint.m_underlineThickness.raw();

    uint32_t codeunitBytes = fontCodeunitBytes(flags);
    if (length % codeunitBytes != 0)
        codeunitBytes = 1;

    bool reverse = (flags & Font::PaintFlag_Reversed) != 0;
    PDFText::PreparedRun textRun;
    err = m_fontMapper.prepareTextRun(chunk, length, codeunitBytes, reverse,
                                      m_fontRecord, m_winAnsiFontRecord, textRun);
    if (err || textRun.fontRecord() == nullptr)
        return err;

    Font::PaintTransform paintMatrix = (flags & Font::PaintFlag_Matrix) != 0
        ? fontPaint.m_matrix : Font::PaintTransform::identity();
    Geometry::LinearTransform textMatrix = paintMatrix;
    Font::Point origin = start + paintMatrix.translation();
    if (m_fontTransformUsed) {
        textMatrix *= m_fontTransform;
        origin += fontTransformOffset(m_fontTransform, m_fontSize).transformBy(paintMatrix);
    }

    bool cidRun = textRun.fontRecord()->programme() == PDF::FontProgramme_CIDType0C;
    const AcornFont::Metrics& metrics = m_fontMapper.metrics();
    bool kern = cidRun && (flags & Font::PaintFlag_Kern) != 0 && metrics.hasKerns();
    int32_t fontSizeNumerator = m_fontSize.raw() * 5 * m_job.gc().fontScaleY();
    ScopedPtr<Font::Offset> positions;
    if (cidRun && textRun.length() > 2 &&
        (fontPaint.m_adjustments.hasAdjustments() || metrics.hasVerticalAdvances(kern) ||
         m_fontSizeX != m_fontSize)) {
        int32_t sizeX = m_fontSizeX.raw() * 5 * m_job.gc().fontScaleY();
        err = positionCIDRun(paint, textRun, m_fontMapper, codeunitBytes,
                             textMatrix, sizeX, fontSizeNumerator, kern, positions);
        if (err)
            return err;
    }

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
    if ((err = output.writeReal(fontSizeNumerator, 32)) != nullptr)
        return err;
    if ((err = output.str(" Tf\n")) != nullptr)
        return err;
    if ((err = fontOutputTextMatrix(textMatrix, origin, output)) != nullptr)
        return err;

    if (positions.get() != nullptr || (kern && textRun.length() > 2)) {
        err = outputCIDText(textRun, positions.get(), metrics, textMatrix, origin,
                            fontSizeNumerator, output);
    } else {
        if (reverse && !cidRun) {
            if (codeunitBytes > 1) {
                uint8_t* units = nullptr;
                if ((err = fontMakeReversedUnits(chunk, length, codeunitBytes, &units)) != nullptr)
                    return err;
                ScopedPtr<uint8_t> reversed;
                reversed.reset(units);
                err = output_PSstring(reversed.get(), length, output);
            } else {
                err = output_PSstringBackwards(textRun.text(), textRun.length(), output);
            }
        } else {
            err = output_PSstring(textRun.text(), textRun.length(), output);
        }
        if (!err)
            err = output.str("Tj\n");
    }
    if (err)
        return err;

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
