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
#include "Font/CIDSubset.h"

#include "RLibX/Utils/ScopedPtr.h"
#include "RLibX/Utils/StringView.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __CC_NORCROFT
#define SEPARATOR '.'
#else
#define SEPARATOR '/'
#endif

static const char* fontWinAnsiGlyphName(uint8_t code)
{
    static const char* names[256] = {
        ".notdef", ".notdef", ".notdef", ".notdef",
        ".notdef", ".notdef", ".notdef", ".notdef",
        ".notdef", ".notdef", ".notdef", ".notdef",
        ".notdef", ".notdef", ".notdef", ".notdef",
        ".notdef", ".notdef", ".notdef", ".notdef",
        ".notdef", ".notdef", ".notdef", ".notdef",
        ".notdef", ".notdef", ".notdef", ".notdef",
        ".notdef", ".notdef", ".notdef", ".notdef",
        "space", "exclam", "quotedbl", "numbersign",
        "dollar", "percent", "ampersand", "quotesingle",
        "parenleft", "parenright", "asterisk", "plus",
        "comma", "hyphen", "period", "slash",
        "zero", "one", "two", "three",
        "four", "five", "six", "seven",
        "eight", "nine", "colon", "semicolon",
        "less", "equal", "greater", "question",
        "at", "A", "B", "C",
        "D", "E", "F", "G",
        "H", "I", "J", "K",
        "L", "M", "N", "O",
        "P", "Q", "R", "S",
        "T", "U", "V", "W",
        "X", "Y", "Z", "bracketleft",
        "backslash", "bracketright", "asciicircum", "underscore",
        "grave", "a", "b", "c",
        "d", "e", "f", "g",
        "h", "i", "j", "k",
        "l", "m", "n", "o",
        "p", "q", "r", "s",
        "t", "u", "v", "w",
        "x", "y", "z", "braceleft",
        "bar", "braceright", "asciitilde", ".notdef",
        "Euro", ".notdef", "quotesinglbase", "florin",
        "quotedblbase", "ellipsis", "dagger", "daggerdbl",
        "circumflex", "perthousand", "Scaron", "guilsinglleft",
        "OE", ".notdef", "Zcaron", ".notdef",
        ".notdef", "quoteleft", "quoteright", "quotedblleft",
        "quotedblright", "bullet", "endash", "emdash",
        "tilde", "trademark", "scaron", "guilsinglright",
        "oe", ".notdef", "zcaron", "Ydieresis",
        "space", "exclamdown", "cent", "sterling",
        "currency", "yen", "brokenbar", "section",
        "dieresis", "copyright", "ordfeminine", "guillemotleft",
        "logicalnot", "hyphen", "registered", "macron",
        "degree", "plusminus", "twosuperior", "threesuperior",
        "acute", "mu", "paragraph", "periodcentered",
        "cedilla", "onesuperior", "ordmasculine", "guillemotright",
        "onequarter", "onehalf", "threequarters", "questiondown",
        "Agrave", "Aacute", "Acircumflex", "Atilde",
        "Adieresis", "Aring", "AE", "Ccedilla",
        "Egrave", "Eacute", "Ecircumflex", "Edieresis",
        "Igrave", "Iacute", "Icircumflex", "Idieresis",
        "Eth", "Ntilde", "Ograve", "Oacute",
        "Ocircumflex", "Otilde", "Odieresis", "multiply",
        "Oslash", "Ugrave", "Uacute", "Ucircumflex",
        "Udieresis", "Yacute", "Thorn", "germandbls",
        "agrave", "aacute", "acircumflex", "atilde",
        "adieresis", "aring", "ae", "ccedilla",
        "egrave", "eacute", "ecircumflex", "edieresis",
        "igrave", "iacute", "icircumflex", "idieresis",
        "eth", "ntilde", "ograve", "oacute",
        "ocircumflex", "otilde", "odieresis", "divide",
        "oslash", "ugrave", "uacute", "ucircumflex",
        "udieresis", "yacute", "thorn", "ydieresis"
    };

    if (strcmp(names[code], ".notdef") == 0)
        return nullptr;

    return names[code];
}

PDFFontChunkPainter::PDFFontChunkPainter(JobWS& job)
    : m_job(job)
    , m_painter(*this, job)
    , m_fontRecord(nullptr)
    , m_winAnsiFontRecord(nullptr)
    , m_riscosWinAnsiFontRecord(nullptr)
    , m_riscosCIDFontRecord(nullptr)
    , m_simpleEncoding(PDFFont::SimpleEncoding_None)
    , m_riscosFontFace()
    , m_riscosFontFaceLoaded(false)
    , m_fontSize(Font::PointSize::fromRaw(160))
    , m_fontTransformUsed(false)
{
    for (uint32_t i = 0; i < 256; ++i) {
        m_riscosGlyphCodeAvailable[i] = false;
        m_riscosGlyphCodeForCode[i] = 0;
        m_riscosCIDCodeAvailable[i] = false;
        m_riscosCIDForCode[i] = 0;
    }
}

static bool fontAppendDirectoryComponent(char* out,
                                         uint32_t outSize,
                                         uint32_t& pos,
                                         const Utils::StringView& component)
{
    if (component.empty())
        return true;

#ifndef __CC_NORCROFT
    if (pos != 0 && out[pos - 1] != SEPARATOR) {
        if (pos + 1 >= outSize)
            return false;
        out[pos++] = SEPARATOR;
    }
#endif

    const char* ptr = component.data();
    const char* end = component.end();
    while (ptr < end) {
        char c = *ptr++;
        if (c == '.')
            c = SEPARATOR;
        if (pos + 1 >= outSize)
            return false;
        out[pos++] = c;
    }
    out[pos] = '\0';
    return true;
}

static bool fontResolveOutlineDirectory(const Font::Identifier& id,
                                        char* out,
                                        uint32_t outSize)
{
    const char* root = getenv("PDRIVERPDF_FONT_ROOT");
    if (root == nullptr)
        root = getenv("PDF_FONT_ROOT");
    if (root == nullptr)
        root = "Font:";

    Utils::StringView name = id.locateName();
    if (name.isNull())
        return false;

    uint32_t rootLength = (uint32_t)strlen(root);
    if (rootLength + 1 > outSize)
        return false;

    memcpy(out, root, rootLength);
    out[rootLength] = '\0';

    uint32_t pos = rootLength;

    return fontAppendDirectoryComponent(out, outSize, pos, name);
}

static bool fontReadMatrixComponent(const char*& ptr,
                                    const char* end,
                                    int32_t& value)
{
    while (ptr < end && (*ptr == ' ' || *ptr == '\t'))
        ++ptr;

    bool negative = false;
    if (ptr < end && (*ptr == '-' || *ptr == '+'))
        negative = *ptr++ == '-';

    if (ptr >= end || *ptr < '0' || *ptr > '9')
        return false;

    int32_t result = 0;
    while (ptr < end && *ptr >= '0' && *ptr <= '9')
        result = result * 10 + (*ptr++ - '0');

    value = negative ? -result : result;
    return true;
}

static bool fontReadMatrix(const Utils::StringView& text,
                           Font::FindTransform& matrix)
{
    if (text.isNull())
        return false;

    const char* ptr = text.data();
    const char* end = text.end();
    int32_t raw[6];
    for (uint32_t i = 0; i < 6; ++i) {
        if (!fontReadMatrixComponent(ptr, end, raw[i]))
            return false;
    }

    matrix.setRaw(raw);
    return true;
}

static bool fontReadIdentifierMatrix(const Font::Identifier& id,
                                     Font::FindTransform& matrix)
{
    return fontReadMatrix(id.findField(Font::Identifier::Field_Matrix), matrix);
}

static bool fontSimpleEncodingIsAcornLatin(PDFFont::SimpleEncoding encoding)
{
    return encoding >= PDFFont::SimpleEncoding_AcornLatin1WinAnsi &&
           encoding <= PDFFont::SimpleEncoding_AcornLatin10WinAnsi;
}

static bool fontMakeEmbeddedName(char* out,
                                 uint32_t outSize,
                                 const char* prefix,
                                 const char* resolvedDirectory)
{
    uint32_t pos = 0;
    while (*prefix != '\0') {
        if (pos + 1 >= outSize)
            return false;
        out[pos++] = *prefix++;
    }

    const char* name = resolvedDirectory;
    const char* lastSlash = strrchr(resolvedDirectory, '/');
    if (lastSlash != nullptr)
        name = lastSlash + 1;

    const char* parentStart = resolvedDirectory;
    const char* parentEnd = name;
    if (lastSlash != nullptr) {
        parentEnd = lastSlash;
        const char* parentSlash = parentEnd;
        while (parentSlash > resolvedDirectory && parentSlash[-1] != '/')
            --parentSlash;
        parentStart = parentSlash;
    }

    const char* parts[2] = { parentStart, name };
    const char* ends[2] = { parentEnd, resolvedDirectory + strlen(resolvedDirectory) };
    for (uint32_t part = 0; part < 2; ++part) {
        if (parts[part] >= ends[part])
            continue;
        if (pos + 1 >= outSize)
            return false;
        out[pos++] = '-';
        for (const char* ptr = parts[part]; ptr < ends[part]; ++ptr) {
            char c = *ptr;
            if (!((c >= 'A' && c <= 'Z') ||
                  (c >= 'a' && c <= 'z') ||
                  (c >= '0' && c <= '9')))
                c = '-';
            if (pos + 1 >= outSize)
                return false;
            out[pos++] = c;
        }
    }

    out[pos] = '\0';
    return pos != 0;
}

static MyError fontOutputRealSpace(int32_t numerator,
                                   int32_t denominator,
                                   Output& output)
{
    MyError err = output.writeReal(numerator, denominator);
    if (err)
        return err;

    return output.str(' ');
}

static MyError fontOutputMillipointSpace(OS::Millipoint value,
                                         Output& output)
{
    return fontOutputRealSpace(value.raw(), 400, output);
}

static MyError fontOutputTextMatrix(const Font::PaintTransform& matrix,
                                    const Font::Point& pos,
                                    Output& output)
{
    MyError err;

    if ((err = fontOutputRealSpace(matrix.a.raw(), 65536, output)) != nullptr)
        return err;
    if ((err = fontOutputRealSpace(matrix.b.raw(), 65536, output)) != nullptr)
        return err;
    if ((err = fontOutputRealSpace(matrix.c.raw(), 65536, output)) != nullptr)
        return err;
    if ((err = fontOutputRealSpace(matrix.d.raw(), 65536, output)) != nullptr)
        return err;
    if ((err = fontOutputMillipointSpace(pos.x, output)) != nullptr)
        return err;
    if ((err = fontOutputMillipointSpace(pos.y, output)) != nullptr)
        return err;

    return output.str("Tm\n");
}

static MyError fontOutputTextMatrixValues(int32_t a,
                                          int32_t b,
                                          int32_t c,
                                          int32_t d,
                                          const Font::Point& pos,
                                          Output& output)
{
    MyError err;

    if ((err = fontOutputRealSpace(a, 65536, output)) != nullptr)
        return err;
    if ((err = fontOutputRealSpace(b, 65536, output)) != nullptr)
        return err;
    if ((err = fontOutputRealSpace(c, 65536, output)) != nullptr)
        return err;
    if ((err = fontOutputRealSpace(d, 65536, output)) != nullptr)
        return err;
    if ((err = fontOutputMillipointSpace(pos.x, output)) != nullptr)
        return err;
    if ((err = fontOutputMillipointSpace(pos.y, output)) != nullptr)
        return err;

    return output.str("Tm\n");
}

static MyError fontOutputIdentityTextMatrix(const Font::Point& pos,
                                            Output& output)
{
    MyError err;
    if ((err = output.str("1 0 0 1 ")) != nullptr)
        return err;
    if ((err = fontOutputMillipointSpace(pos.x, output)) != nullptr)
        return err;
    if ((err = fontOutputMillipointSpace(pos.y, output)) != nullptr)
        return err;

    return output.str("Tm\n");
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
                                               const Font::FindTransform& transform,
                                               Font::PointSize fontSize,
                                               const Font::Point& pos,
                                               Output& output)
{
    int32_t a = (int32_t)(((int64_t)matrix.a.raw() * transform.a.raw() +
                           (int64_t)matrix.c.raw() * transform.b.raw()) >> 16);
    int32_t b = (int32_t)(((int64_t)matrix.b.raw() * transform.a.raw() +
                           (int64_t)matrix.d.raw() * transform.b.raw()) >> 16);
    int32_t c = (int32_t)(((int64_t)matrix.a.raw() * transform.c.raw() +
                           (int64_t)matrix.c.raw() * transform.d.raw()) >> 16);
    int32_t d = (int32_t)(((int64_t)matrix.b.raw() * transform.c.raw() +
                           (int64_t)matrix.d.raw() * transform.d.raw()) >> 16);

    Font::Point transformedPos = pos + fontMatrixTransformOffset(matrix,
                                                                 transform,
                                                                 fontSize);

    return fontOutputTextMatrixValues(a, b, c, d, transformedPos, output);
}

static MyError fontOutputTransformedIdentityTextMatrix(const Font::FindTransform& transform,
                                                       Font::PointSize fontSize,
                                                       const Font::Point& pos,
                                                       Output& output)
{
    Font::Point transformedPos = pos + fontTransformOffset(transform, fontSize);
    return fontOutputTextMatrixValues(transform.a.raw(),
                                      transform.b.raw(),
                                      transform.c.raw(),
                                      transform.d.raw(),
                                      transformedPos,
                                      output);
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

static MyError fontMakeCIDUnits(const uint8_t* chunk,
                                uint32_t length,
                                const uint16_t cids[256],
                                bool reverse,
                                uint8_t** cidOut)
{
    *cidOut = nullptr;
    if (chunk == nullptr || length == 0)
        return nullptr;

    ScopedPtr<uint8_t> block;
    if (!block.allocate(length * 2))
        return MyError::OOM();

    uint8_t* dst = block.get();
    for (uint32_t i = 0; i < length; ++i) {
        uint32_t sourceIndex = reverse ? (length - 1 - i) : i;
        uint16_t cid = cids[chunk[sourceIndex]];
        dst[i * 2] = (uint8_t)(cid >> 8);
        dst[(i * 2) + 1] = (uint8_t)cid;
    }

    *cidOut = block.release();
    return nullptr;
}

static bool fontNextUTF8(const uint8_t* bytes,
                         uint32_t length,
                         uint32_t& pos,
                         uint32_t& unicode)
{
    if (pos >= length)
        return false;

    uint32_t first = bytes[pos++];
    if (first <= 0x7f) {
        unicode = first;
        return true;
    }

    uint32_t need = 0;
    uint32_t code = 0;
    uint32_t minValue = 0;
    if ((first & 0xe0) == 0xc0) {
        need = 1;
        code = first & 0x1f;
        minValue = 0x80;
    } else if ((first & 0xf0) == 0xe0) {
        need = 2;
        code = first & 0x0f;
        minValue = 0x800;
    } else if ((first & 0xf8) == 0xf0) {
        need = 3;
        code = first & 0x07;
        minValue = 0x10000;
    } else {
        unicode = 0xfffd;
        return true;
    }

    if (pos + need > length) {
        unicode = 0xfffd;
        pos = length;
        return true;
    }

    for (uint32_t i = 0; i < need; ++i) {
        uint32_t cont = bytes[pos];
        if ((cont & 0xc0) != 0x80) {
            unicode = 0xfffd;
            return true;
        }
        ++pos;
        code = (code << 6) | (cont & 0x3f);
    }

    if (code < minValue ||
        code > 0x10ffff ||
        (code >= 0xd800 && code <= 0xdfff))
        code = 0xfffd;

    unicode = code;
    return true;
}

static bool fontCIDRecordHasCID(const PDF::CIDType0CFontRecord* fontRecord, uint16_t cid)
{
    if (fontRecord == nullptr)
        return false;

    return fontRecord->contains(cid);
}

static MyError fontMakeUTF8WinAnsiString(const uint8_t* bytes,
                                         uint32_t length,
                                         const uint8_t*& mappedBytes,
                                         uint8_t*& mappedAlloc,
                                         uint32_t& mappedLength,
                                         bool& mappable)
{
    mappedBytes = bytes;
    mappedAlloc = nullptr;
    mappedLength = length;
    mappable = false;

    ScopedPtr<uint8_t> mapped;
    if (!mapped.allocate(length))
        return MyError::OOM();

    uint32_t inPos = 0;
    uint32_t outPos = 0;
    bool changed = false;
    while (inPos < length) {
        uint32_t before = inPos;
        uint32_t unicode = 0;
        if (!fontNextUTF8(bytes, length, inPos, unicode))
            return nullptr;

        uint8_t winAnsi = 0;
        if (!PDFFont::mapUnicodeToWinAnsi(unicode, winAnsi))
            return nullptr;

        mapped[outPos++] = winAnsi;
        if (inPos - before != 1 || winAnsi != bytes[before])
            changed = true;
    }

    mappable = true;
    mappedLength = outPos;
    if (!changed)
        return nullptr;

    mappedBytes = mapped.get();
    mappedAlloc = mapped.release();
    return nullptr;
}

static MyError fontMakeUTF8CIDUnits(const uint8_t* bytes,
                                    uint32_t length,
                                    const PDF::CIDType0CFontRecord* fontRecord,
                                    bool reverse,
                                    uint8_t** cidOut,
                                    uint32_t& cidLength,
                                    bool& mappable)
{
    *cidOut = nullptr;
    cidLength = 0;
    mappable = false;

    ScopedPtr<uint16_t> cids;
    if (!cids.allocate(length))
        return MyError::OOM();

    uint32_t inPos = 0;
    uint32_t cidCount = 0;
    while (inPos < length) {
        uint32_t unicode = 0;
        if (!fontNextUTF8(bytes, length, inPos, unicode))
            return nullptr;
        if (unicode == 0 || unicode > 0xffff)
            return nullptr;

        uint16_t cid = (uint16_t)unicode;
        if (!fontCIDRecordHasCID(fontRecord, cid))
            return nullptr;

        cids[cidCount++] = cid;
    }

    ScopedPtr<uint8_t> block;
    if (!block.allocate(cidCount * 2))
        return MyError::OOM();

    uint8_t* dst = block.get();
    for (uint32_t i = 0; i < cidCount; ++i) {
        uint32_t sourceIndex = reverse ? (cidCount - 1 - i) : i;
        uint16_t cid = cids[sourceIndex];
        dst[i * 2] = (uint8_t)(cid >> 8);
        dst[(i * 2) + 1] = (uint8_t)cid;
    }

    *cidOut = block.release();
    cidLength = cidCount * 2;
    mappable = true;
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
    Font::ScanStringFlag scanFlags = Font::ScanStringFlag_None;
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
    coordBlock.space = spaceAdd;
    coordBlock.letter = charAdd;
    coordBlock.split = -1;

    return Font::scanString(font, text, length, scanFlags, coordBlock, offset);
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

    MyError err = output_save(job);
    if (err)
        return err;

    if ((err = fontOutputMillipointSpace(OS::Millipoint(lineWidth), output)) != nullptr)
        return err;
    if ((err = output.str("w\n")) != nullptr)
        return err;

    if ((err = fontOutputMillipointSpace(OS::Millipoint(sx), output)) != nullptr)
        return err;
    if ((err = fontOutputMillipointSpace(OS::Millipoint(sy), output)) != nullptr)
        return err;
    if ((err = output.str("m\n")) != nullptr)
        return err;

    if ((err = fontOutputMillipointSpace(OS::Millipoint(ex), output)) != nullptr)
        return err;
    if ((err = fontOutputMillipointSpace(OS::Millipoint(ey), output)) != nullptr)
        return err;
    if ((err = output.str("l\nS\n")) != nullptr)
        return err;

    return output_restore(job);
}

void PDFFontChunkPainter::resetCurrentFont()
{
#if PDFTextSpeedUps
    m_job.m_context.current().m_font = 0xffffffffu;
#else
    m_currentPDFFont = 0xffffffffu;
#endif
    m_fontRecord = nullptr;
    m_winAnsiFontRecord = nullptr;
    m_riscosWinAnsiFontRecord = nullptr;
    m_riscosCIDFontRecord = nullptr;
    m_simpleEncoding = PDFFont::SimpleEncoding_None;
    m_riscosFontFaceLoaded = false;
    m_riscosGlyphCodeMap.clear();
    m_fontTransformUsed = false;
    m_fontTransform = Font::FindTransform::identity();
    for (uint32_t i = 0; i < 256; ++i) {
        m_riscosGlyphCodeAvailable[i] = false;
        m_riscosGlyphCodeForCode[i] = 0;
        m_riscosCIDCodeAvailable[i] = false;
        m_riscosCIDForCode[i] = 0;
    }
}

bool PDFFontChunkPainter::changeFont(FontHandle font)
{
#if PDFTextSpeedUps
    GraphicsContext& ctx(m_job.m_context.current());
    if (ctx.m_font == font)
        return false;

    ctx.m_font = font;
    return true;
#else
    if (m_currentPDFFont == font)
        return false;

    m_currentPDFFont = font;
    return true;
#endif
}

MyError PDFFontChunkPainter::selectFont(FontHandle font, const Font::ReadDefn& defn)
{
    Utils::String resolution = m_job.FontNameEntry().resolveForHandlePDF(font,
                                                                              defn.getIdentifier(),
                                                                            m_job.jobfontlist,
                                                                            FontNameEntry::Word(PDriverMiscOp_PS_Font),
                                                                            FontNameEntry::Word(PDriverMiscOp_PS_DF));

    MyError err = nullptr;
    m_fontRecord = nullptr;
    m_winAnsiFontRecord = nullptr;
    m_riscosWinAnsiFontRecord = nullptr;
    m_riscosCIDFontRecord = nullptr;
    m_simpleEncoding = PDFFont::simpleEncodingForIdentifier(defn.getIdentifier());
    m_riscosFontFaceLoaded = false;
    m_fontTransformUsed = false;
    m_fontTransform = Font::FindTransform::identity();
    Font::FindTransform identifierMatrix;
    bool identifierTransformUsed = fontReadIdentifierMatrix(defn.getIdentifier(),
                                                            identifierMatrix);
    for (uint32_t i = 0; i < 256; ++i) {
        m_riscosCIDCodeAvailable[i] = false;
        m_riscosCIDForCode[i] = 0;
    }
    char outlineDirectory[768];
    if (fontResolveOutlineDirectory(defn.getIdentifier(),
                                    outlineDirectory,
                                    sizeof(outlineDirectory)))
    {
        m_riscosFontFaceLoaded = m_riscosFontFace.load(outlineDirectory);
        if (m_riscosFontFaceLoaded) {
            err = loadRiscosGlyphCodeMap(font);
            if (err)
                return err;

            if (m_riscosFontFace.transformUsed()) {
                m_fontTransform = m_riscosFontFace.transform();
                m_fontTransformUsed = !m_fontTransform.isIdentity();
            }

            updateRiscosCIDEncodingMap();
        }
    }

    if (!m_riscosFontFaceLoaded) {
        err = m_job.m_pdfDocument.registerFont(resolution.name(),
                                               PDF::FontEncoding_BuiltIn,
                                               m_fontRecord);
        if (err)
            return err;
    }

    if (!m_riscosFontFaceLoaded &&
        m_simpleEncoding != PDFFont::SimpleEncoding_None &&
        m_simpleEncoding != PDFFont::SimpleEncoding_UTF8) {
        err = m_job.m_pdfDocument.registerFont(resolution.name(),
                                               PDF::FontEncoding_WinAnsi,
                                               m_winAnsiFontRecord);
        if (err)
            return err;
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

    return nullptr;
}

MyError PDFFontChunkPainter::loadRiscosGlyphCodeMap(FontHandle font)
{
    m_riscosGlyphCodeMap.clear();
    for (uint32_t i = 0; i < 256; ++i) {
        m_riscosGlyphCodeAvailable[i] = false;
        m_riscosGlyphCodeForCode[i] = 0;
    }

    uint32_t character = 0;
    for (;;) {
        int32_t nextCharacter = -1;
        int32_t internalCode = -1;
        MyError err = Font::enumerateCharacters(font,
                                                character,
                                                nextCharacter,
                                                internalCode);
        if (err != nullptr) {
            for (uint32_t i = 1; i < 256; ++i) {
                m_riscosGlyphCodeAvailable[i] = true;
                m_riscosGlyphCodeForCode[i] = i;
            }
            return nullptr;
        }

        if (character < 256 && internalCode >= 0) {
            m_riscosGlyphCodeAvailable[character] = true;
            m_riscosGlyphCodeForCode[character] = (uint32_t)internalCode;
        }
        if (internalCode >= 0) {
            PDFRiscosGlyphCodeMapEntry entry;
            entry.character = character;
            entry.glyphCode = (uint32_t)internalCode;
            if (!m_riscosGlyphCodeMap.append(entry))
                return MyError::OOM();
        }

        if (nextCharacter < 0)
            return nullptr;
        if ((uint32_t)nextCharacter <= character)
            return nullptr;

        character = (uint32_t)nextCharacter;
    }
}

bool PDFFontChunkPainter::riscosGlyphCodeForCharacter(uint32_t character,
                                                      uint32_t& glyphCode) const
{
    if (character < 256 && m_riscosGlyphCodeAvailable[character]) {
        glyphCode = m_riscosGlyphCodeForCode[character];
        return true;
    }

    for (uint32_t i = 0; i < m_riscosGlyphCodeMap.size(); ++i) {
        if (m_riscosGlyphCodeMap[i].character != character)
            continue;

        glyphCode = m_riscosGlyphCodeMap[i].glyphCode;
        return true;
    }

    return false;
}

MyError PDFFontChunkPainter::registerRiscosWinAnsiFont()
{
    if (!m_riscosFontFaceLoaded || m_riscosWinAnsiFontRecord != nullptr)
        return nullptr;

    char fontName[96];
    if (!fontMakeEmbeddedName(fontName,
                              sizeof(fontName),
                              "PDRW",
                              m_riscosFontFace.resolvedDirectory()))
        return nullptr;

    Utils::String name;
    if (!name.init(fontName))
        return MyError::OOM();

    MyError err = m_job.m_pdfDocument.registerDynamicType1CFont(name,
                                                                PDF::FontEncoding_WinAnsi,
                                                                m_riscosWinAnsiFontRecord);
    if (err)
        return err;

    return nullptr;
}

MyError PDFFontChunkPainter::registerRiscosCIDFallbackFont()
{
    if (!m_riscosFontFaceLoaded || m_riscosCIDFontRecord != nullptr)
        return nullptr;

    char fontName[96];
    if (!fontMakeEmbeddedName(fontName,
                              sizeof(fontName),
                              "PDRU",
                              m_riscosFontFace.resolvedDirectory()))
        return nullptr;

    Utils::String name;
    if (!name.init(fontName))
        return MyError::OOM();

    MyError err = m_job.m_pdfDocument.registerDynamicCIDType0CFont(name,
                                                                   m_riscosCIDFontRecord);
    if (err)
        return err;

    return nullptr;
}

MyError PDFFontChunkPainter::ensureRiscosWinAnsiGlyphs(const uint8_t* bytes,
                                                       uint32_t length,
                                                       bool utf8Text,
                                                       bool& complete)
{
    complete = false;
    if (!m_riscosFontFaceLoaded)
        return nullptr;

    if (m_riscosWinAnsiFontRecord == nullptr) {
        MyError err = registerRiscosWinAnsiFont();
        if (err)
            return err;
    }
    if (m_riscosWinAnsiFontRecord == nullptr)
        return nullptr;

    if (!utf8Text && !fontSimpleEncodingIsAcornLatin(m_simpleEncoding))
        return nullptr;

    uint32_t pos = 0;
    while (pos < length) {
        uint32_t character = 0;
        uint8_t winAnsi = 0;

        if (utf8Text) {
            if (!fontNextUTF8(bytes, length, pos, character))
                return nullptr;
            if (!PDFFont::mapUnicodeToWinAnsi(character, winAnsi))
                return nullptr;
        } else {
            character = bytes[pos++];
            if (!PDFFont::mapAcornLatinToWinAnsi(m_simpleEncoding,
                                                 (uint8_t)character,
                                                 winAnsi))
                return nullptr;
        }

        if (m_riscosWinAnsiFontRecord->contains(winAnsi))
            continue;

        const char* glyphName = fontWinAnsiGlyphName(winAnsi);
        if (glyphName == nullptr)
            return nullptr;

        uint16_t sid = (uint16_t)(391 + m_riscosWinAnsiFontRecord->subset().glyphCount());
        if (winAnsi == 32 || winAnsi == 160) {
            if (!m_riscosFontFace.addBlankGlyphToSubset(32,
                                                        winAnsi,
                                                        glyphName,
                                                        sid,
                                                        m_riscosWinAnsiFontRecord->subset()))
                return nullptr;
        } else {
            uint32_t glyphCode = 0;
            if (!riscosGlyphCodeForCharacter(character, glyphCode))
                return nullptr;

            if (!m_riscosFontFace.addGlyphToSubset(glyphCode,
                                                   winAnsi,
                                                   glyphName,
                                                   sid,
                                                   m_riscosWinAnsiFontRecord->subset()))
                return nullptr;
        }
    }

    complete = true;
    return nullptr;
}

MyError PDFFontChunkPainter::ensureRiscosCIDGlyphs(const uint8_t* bytes,
                                                   uint32_t length,
                                                   bool utf8Text,
                                                   bool& complete)
{
    complete = false;
    if (!m_riscosFontFaceLoaded)
        return nullptr;

    if (m_riscosCIDFontRecord == nullptr) {
        MyError err = registerRiscosCIDFallbackFont();
        if (err)
            return err;
    }
    if (m_riscosCIDFontRecord == nullptr)
        return nullptr;

    if (!utf8Text && !fontSimpleEncodingIsAcornLatin(m_simpleEncoding))
        return nullptr;

    uint32_t pos = 0;
    while (pos < length) {
        uint32_t character = 0;
        uint32_t unicode = 0;

        if (utf8Text) {
            if (!fontNextUTF8(bytes, length, pos, unicode))
                return nullptr;
            character = unicode;
        } else {
            character = bytes[pos++];
            if (!PDFFont::mapAcornLatinToUnicode(m_simpleEncoding,
                                                 (uint8_t)character,
                                                 unicode))
                return nullptr;
        }

        if (unicode == 0 || unicode > 0xffff)
            return nullptr;

        uint16_t cid = (uint16_t)unicode;
        if (m_riscosCIDFontRecord->contains(cid))
            continue;

        if (unicode == 32 || unicode == 160) {
            if (!m_riscosFontFace.addBlankGlyphToCIDSubset(32,
                                                           cid,
                                                           unicode,
                                                           m_riscosCIDFontRecord->subset()))
                return nullptr;
        } else {
            uint32_t glyphCode = 0;
            if (!riscosGlyphCodeForCharacter(character, glyphCode))
                return nullptr;

            if (!m_riscosFontFace.addGlyphToCIDSubset(glyphCode,
                                                      cid,
                                                      unicode,
                                                      m_riscosCIDFontRecord->subset()))
                return nullptr;
        }
    }

    complete = true;
    return nullptr;
}

void PDFFontChunkPainter::updateRiscosCIDEncodingMap()
{
    for (uint32_t i = 0; i < 256; ++i) {
        m_riscosCIDCodeAvailable[i] = false;
        m_riscosCIDForCode[i] = 0;
    }

    if (!fontSimpleEncodingIsAcornLatin(m_simpleEncoding))
        return;

    for (uint32_t sourceCode = 1; sourceCode < 256; ++sourceCode) {
        uint32_t unicode = 0;
        if (!PDFFont::mapAcornLatinToUnicode(m_simpleEncoding,
                                             (uint8_t)sourceCode,
                                             unicode))
            continue;
        if (unicode == 0 || unicode > 0xffff)
            continue;

        m_riscosCIDCodeAvailable[sourceCode] = true;
        m_riscosCIDForCode[sourceCode] = (uint16_t)unicode;
    }
}

bool PDFFontChunkPainter::canUseRiscosCIDFallbackString(const uint8_t* bytes,
                                                        uint32_t length) const
{
    if (!m_riscosFontFaceLoaded)
        return false;

    for (uint32_t i = 0; i < length; ++i) {
        if (!m_riscosCIDCodeAvailable[bytes[i]])
            return false;
    }

    return true;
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

    if ((err = ensure_OScoords(output, m_job)) != nullptr)
        return err;

    OS::Millipoint width = rect.x1 - rect.x0;
    OS::Millipoint height = rect.y1 - rect.y0;
    if (width <= 0 || height <= 0)
        return nullptr;

    if ((err = fontOutputMillipointSpace(rect.x0, output)) != nullptr)
        return err;
    if ((err = fontOutputMillipointSpace(rect.y0, output)) != nullptr)
        return err;
    if ((err = fontOutputMillipointSpace(width, output)) != nullptr)
        return err;
    if ((err = fontOutputMillipointSpace(height, output)) != nullptr)
        return err;

    return output.str("re\nf\n");
}

MyError PDFFontChunkPainter::paintText(const FontChunkPaint& paint, uint32_t bbGGRR00)
{
    if (m_fontRecord == nullptr && !m_riscosFontFaceLoaded)
        return nullptr;

    MyError err = nullptr;
    Output& output(m_job.output());
    const FontPaintState& fontPaint = paint.state();
    const uint8_t* chunk = paint.chunk();
    uint32_t length = (uint32_t)paint.length();

    if (length == 0)
        return nullptr;

    uint32_t flags = fontPaint.m_flags;

    if ((err = colour_setrealrgb(bbGGRR00, m_job)) != nullptr)
        return err;
#if PSCoordSpeedUps
    if ((err = colour_ensure(m_job)) != nullptr)
        return err;
#endif

    if ((err = ensure_OScoords(output, m_job)) != nullptr)
        return err;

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

    int needsPositioning = 0;

    if (spaceAdd.dx != 0 || spaceAdd.dy != 0 || charAdd.dx != 0 || charAdd.dy != 0)
        needsPositioning = 1;
    if ((flags & Font::PaintFlag_Kern) != 0)
        needsPositioning = 1;

    uint32_t codeunitBytes = fontCodeunitBytes(flags);
    if (codeunitBytes == 0 || (length % codeunitBytes) != 0)
        codeunitBytes = 1;
    uint32_t codeunitCount = length / codeunitBytes;
    if (codeunitCount == 0) {
        codeunitBytes = 1;
        codeunitCount = length;
    }

    const uint8_t* renderChunk = chunk;
    uint8_t* renderAlloc = nullptr;
    const uint8_t* textChunk = chunk;
    uint8_t* textAlloc = nullptr;
    uint32_t textLength = length;
    uint32_t textCodeunitBytes = codeunitBytes;
    PDF::FontRecord* fontRecord = m_fontRecord;
    bool utf8Text = codeunitBytes == 1 &&
                    m_simpleEncoding == PDFFont::SimpleEncoding_UTF8;

    if ((flags & Font::PaintFlag_Reversed) != 0 &&
        codeunitCount > 1 &&
        (needsPositioning || codeunitBytes > 1)) {
        if ((err = fontMakeReversedUnits(chunk, length, codeunitBytes, &renderAlloc)) != nullptr)
            return err;
        renderChunk = renderAlloc;
    }

    textChunk = renderChunk;
    if (codeunitBytes == 1 &&
        (m_winAnsiFontRecord != nullptr || m_riscosFontFaceLoaded)) {
        bool mappable = false;
        if (utf8Text && !needsPositioning) {
            err = fontMakeUTF8WinAnsiString(renderChunk,
                                            length,
                                            textChunk,
                                            textAlloc,
                                            textLength,
                                            mappable);
        } else if (!utf8Text) {
            err = PDFFont::makeSimpleString(m_simpleEncoding,
                                            renderChunk,
                                            length,
                                            textChunk,
                                            textAlloc,
                                            mappable);
            textLength = length;
        }
        if (err)
            goto cleanup;

        if (mappable && m_riscosFontFaceLoaded) {
            bool complete = false;
            err = ensureRiscosWinAnsiGlyphs(renderChunk,
                                            length,
                                            utf8Text,
                                            complete);
            if (err)
                goto cleanup;
            if (!complete) {
                mappable = false;
                textChunk = renderChunk;
                textLength = length;
                textCodeunitBytes = codeunitBytes;
            }
        }

        if (mappable && m_riscosWinAnsiFontRecord != nullptr)
            fontRecord = m_riscosWinAnsiFontRecord;
        else if (mappable && m_winAnsiFontRecord != nullptr)
            fontRecord = m_winAnsiFontRecord;
    }

    if (utf8Text &&
        !needsPositioning &&
        fontRecord == m_fontRecord &&
        m_riscosFontFaceLoaded) {
        bool mappable = false;
        bool reverseCID = (flags & Font::PaintFlag_Reversed) != 0 &&
                          renderAlloc == nullptr;
        err = ensureRiscosCIDGlyphs(renderChunk,
                                    length,
                                    true,
                                    mappable);
        if (err)
            goto cleanup;
        if (!mappable)
            goto skipUTF8CID;

        err = fontMakeUTF8CIDUnits(renderChunk,
                                   length,
                                   m_riscosCIDFontRecord,
                                   reverseCID,
                                   &textAlloc,
                                   textLength,
                                   mappable);
        if (err)
            goto cleanup;

        if (mappable) {
            textChunk = textAlloc;
            textCodeunitBytes = 2;
            fontRecord = m_riscosCIDFontRecord;
        }
    }
skipUTF8CID:

    if (!utf8Text &&
        codeunitBytes == 1 &&
        fontRecord == m_fontRecord &&
        canUseRiscosCIDFallbackString(renderChunk, length)) {
        bool reverseCID = (flags & Font::PaintFlag_Reversed) != 0 &&
                          renderAlloc == nullptr;
        bool complete = false;
        err = ensureRiscosCIDGlyphs(renderChunk,
                                    length,
                                    false,
                                    complete);
        if (err)
            goto cleanup;
        if (!complete)
            goto skipSimpleCID;

        err = fontMakeCIDUnits(renderChunk,
                               length,
                               m_riscosCIDForCode,
                               reverseCID,
                               &textAlloc);
        if (err)
            goto cleanup;

        textChunk = textAlloc;
        textLength = length * 2;
        textCodeunitBytes = 2;
        fontRecord = m_riscosCIDFontRecord;
    }
skipSimpleCID:

    if (fontRecord == nullptr)
        goto cleanup;

    if ((err = output.str("BT\n/F")) != nullptr)
        goto cleanup;
    if ((err = output.num(fontRecord->resourceId())) != nullptr)
        goto cleanup;
    if ((err = output.str(' ')) != nullptr)
        goto cleanup;
    // The page CTM is still in OS units, so Tf must be output in OS units too.
    if ((err = output.writeReal(m_fontSize.raw() * 5, 32)) != nullptr)
        goto cleanup;
    if ((err = output.str(" Tf\n")) != nullptr)
        goto cleanup;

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
            goto cleanup;

        if ((flags & Font::PaintFlag_Reversed) != 0) {
            if (renderAlloc != nullptr) {
                err = output_PSstring(textChunk, textLength, output);
            } else {
                if (textCodeunitBytes == 1)
                    err = output_PSstringBackwards(textChunk, textLength, output);
                else
                    err = output_PSstring(textChunk, textLength, output);
            }
        } else {
            err = output_PSstring(textChunk, textLength, output);
        }
        if (err)
            goto cleanup;

        if ((err = output.str("Tj\n")) != nullptr)
            goto cleanup;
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
                    goto cleanup;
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
                goto cleanup;

            const uint8_t* glyph = renderChunk + (i * codeunitBytes);
            if (codeunitBytes == 1)
                glyph = textChunk + (i * textCodeunitBytes);
            if ((err = fontOutputGlyphTJ(glyph, textCodeunitBytes, output)) != nullptr)
                goto cleanup;
        }
    }

    if ((err = output.str("ET\n")) != nullptr)
        goto cleanup;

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
            goto cleanup;
    }

cleanup:
    if (textAlloc != nullptr)
        delete[] textAlloc;
    if (renderAlloc != nullptr)
        delete[] renderAlloc;

    return err;
}
