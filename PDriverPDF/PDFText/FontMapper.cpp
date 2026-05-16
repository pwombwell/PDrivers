#include "Core/PDriver.h"

#include "FontMapper.h"

#include "TextCodec.h"

#include "PDF/Document.h"
#include "PDF/FontRecord.h"
#include "PDFFont/CIDSubset.h"

#include "RLibX/Utils/ScopedPtr.h"
#include "RLibX/Utils/String.h"
#include "RLibX/Utils/StringView.h"

#include <stdlib.h>
#include <string.h>

#ifdef __CC_NORCROFT
#define SEPARATOR '.'
#else
#define SEPARATOR '/'
#endif

namespace PDFText {

static const char* pdfWinAnsiGlyphName(uint8_t code)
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

static bool pdfSimpleEncodingIsAcornLatin(AcornFont::SimpleEncoding encoding)
{
    return encoding >= AcornFont::SimpleEncoding_AcornLatin1WinAnsi &&
           encoding <= AcornFont::SimpleEncoding_AcornLatin10WinAnsi;
}

static bool pdfAppendDirectoryComponent(char* out,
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

static bool pdfResolveOutlineDirectory(const Font::Identifier& id,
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

    return pdfAppendDirectoryComponent(out, outSize, pos, name);
}

static bool pdfMakeEmbeddedName(char* out,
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

static bool pdfCIDRecordHasCID(const PDF::CIDType0CFontRecord* fontRecord,
                               uint16_t cid)
{
    if (fontRecord == nullptr)
        return false;

    return fontRecord->contains(cid);
}

static MyError pdfMakeTextCIDUnits(const uint8_t* bytes,
                                   uint32_t length,
                                   AcornFont::SimpleEncoding encoding,
                                   bool utf8Text,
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

    TextReader reader(bytes, length, encoding, utf8Text);
    DecodedCodepoint codepoint;
    uint32_t cidCount = 0;
    while (reader.next(codepoint)) {
        if (!codepoint.hasUnicode ||
            codepoint.unicode == 0 ||
            codepoint.unicode > 0xffff)
            return nullptr;

        uint16_t cid = (uint16_t)codepoint.unicode;
        if (!pdfCIDRecordHasCID(fontRecord, cid))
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

static MyError pdfMakeCIDUnits(const uint8_t* chunk,
                               uint32_t length,
                               const ByteLookup<uint16_t>& cids,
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
        uint16_t cid = 0;
        if (!cids.value(chunk[sourceIndex], cid))
            return nullptr;
        dst[i * 2] = (uint8_t)(cid >> 8);
        dst[(i * 2) + 1] = (uint8_t)cid;
    }

    *cidOut = block.release();
    return nullptr;
}

static bool pdfCopyGlyphPath(const AcornFont::GlyphPath& path,
                             AcornFont::Glyph& glyph)
{
    for (uint32_t i = 0; i < path.count(); ++i) {
        const AcornFont::GlyphPathOp& op = path.op(i);
        switch (op.type) {
        case AcornFont::GlyphPathOp_MoveTo:
            if (!glyph.path().moveTo(op.p1.x, op.p1.y))
                return false;
            break;
        case AcornFont::GlyphPathOp_LineTo:
            if (!glyph.path().lineTo(op.p1.x, op.p1.y))
                return false;
            break;
        case AcornFont::GlyphPathOp_CurveTo:
            if (!glyph.path().curveTo(op.p1.x, op.p1.y,
                                      op.p2.x, op.p2.y,
                                      op.p3.x, op.p3.y))
                return false;
            break;
        case AcornFont::GlyphPathOp_ClosePath:
            if (!glyph.path().closePath())
                return false;
            break;
        }
    }

    return true;
}

static bool pdfAddGlyphToSubset(const AcornFont::AcornFontFace& fontFace,
                                uint32_t sourceCode,
                                uint8_t subsetCode,
                                const char* name,
                                uint16_t sid,
                                AcornFont::Subset& subset)
{
    AcornFont::GlyphMetrics metrics;
    AcornFont::GlyphPath path;
    if (!fontFace.readGlyphPath(sourceCode, metrics, path))
        return false;

    AcornFont::Glyph* glyph = subset.addGlyph(subsetCode, name, sid, metrics);
    if (glyph == nullptr)
        return false;

    return pdfCopyGlyphPath(path, *glyph);
}

static bool pdfAddBlankGlyphToSubset(const AcornFont::AcornFontFace& fontFace,
                                     uint32_t sourceCode,
                                     uint8_t subsetCode,
                                     const char* name,
                                     uint16_t sid,
                                     AcornFont::Subset& subset)
{
    AcornFont::GlyphMetrics metrics;
    metrics.advanceWidth = fontFace.widthForCode(sourceCode);
    metrics.bbox.set(0, 0, 0, 0);

    return subset.addGlyph(subsetCode, name, sid, metrics) != nullptr;
}

static bool pdfAddGlyphToCIDSubset(const AcornFont::AcornFontFace& fontFace,
                                   uint32_t sourceCode,
                                   uint16_t cid,
                                   uint32_t unicode,
                                   PDFFont::CIDSubset& subset)
{
    AcornFont::GlyphMetrics metrics;
    AcornFont::GlyphPath path;
    if (!fontFace.readGlyphPath(sourceCode, metrics, path))
        return false;

    AcornFont::Glyph* glyph = subset.addGlyph(cid, unicode, metrics);
    if (glyph == nullptr)
        return false;

    return pdfCopyGlyphPath(path, *glyph);
}

static bool pdfAddBlankGlyphToCIDSubset(const AcornFont::AcornFontFace& fontFace,
                                        uint32_t sourceCode,
                                        uint16_t cid,
                                        uint32_t unicode,
                                        PDFFont::CIDSubset& subset)
{
    AcornFont::GlyphMetrics metrics;
    metrics.advanceWidth = fontFace.widthForCode(sourceCode);
    metrics.bbox.set(0, 0, 0, 0);

    return subset.addGlyph(cid, unicode, metrics) != nullptr;
}

void SourceGlyphLookup::clear()
{
    m_byteGlyphs.clear();
    m_sparseGlyphs.clear();
}

MyError SourceGlyphLookup::set(uint32_t character, uint32_t glyphCode)
{
    if (character < 256) {
        m_byteGlyphs.set((uint8_t)character, glyphCode);
        return nullptr;
    }

    GlyphCodeMapEntry entry;
    entry.character = character;
    entry.glyphCode = glyphCode;
    if (!m_sparseGlyphs.append(entry))
        return MyError::OOM();

    return nullptr;
}

bool SourceGlyphLookup::find(uint32_t character, uint32_t& glyphCode) const
{
    if (character < 256 &&
        m_byteGlyphs.value((uint8_t)character, glyphCode)) {
        return true;
    }

    for (uint32_t i = 0; i < m_sparseGlyphs.size(); ++i) {
        if (m_sparseGlyphs[i].character != character)
            continue;

        glyphCode = m_sparseGlyphs[i].glyphCode;
        return true;
    }

    return false;
}

PreparedRun::PreparedRun()
    : m_text(nullptr)
    , m_alloc(nullptr)
    , m_length(0)
    , m_codeunitBytes(1)
    , m_fontRecord(nullptr)
{
}

PreparedRun::~PreparedRun()
{
    delete[] m_alloc;
}

void PreparedRun::reset(const uint8_t* text,
                        uint32_t length,
                        uint32_t codeunitBytes,
                        PDF::FontRecord* fontRecord)
{
    delete[] m_alloc;
    m_alloc = nullptr;
    m_text = text;
    m_length = length;
    m_codeunitBytes = codeunitBytes;
    m_fontRecord = fontRecord;
}

void PreparedRun::setAllocated(uint8_t* text,
                               uint32_t length,
                               uint32_t codeunitBytes,
                               PDF::FontRecord* fontRecord)
{
    delete[] m_alloc;
    m_alloc = text;
    m_text = text;
    m_length = length;
    m_codeunitBytes = codeunitBytes;
    m_fontRecord = fontRecord;
}

FontMapper::FontMapper()
    : m_document(nullptr)
    , m_simpleEncoding(AcornFont::SimpleEncoding_None)
    , m_fontFace()
    , m_fontFaceLoaded(false)
    , m_winAnsiFontRecord(nullptr)
    , m_cidFontRecord(nullptr)
{
    reset();
}

void FontMapper::reset()
{
    m_document = nullptr;
    m_simpleEncoding = AcornFont::SimpleEncoding_None;
    m_fontFaceLoaded = false;
    m_winAnsiFontRecord = nullptr;
    m_cidFontRecord = nullptr;
    m_sourceGlyphs.clear();
    m_unicodeCIDForByte.clear();
}

MyError FontMapper::selectFont(PDF::Document& document,
                               FontHandle font,
                               const Font::Identifier& identifier,
                               AcornFont::SimpleEncoding encoding,
                               Font::FindTransform& fontTransform,
                               bool& fontTransformUsed)
{
    reset();
    m_document = &document;
    m_simpleEncoding = encoding;

    char outlineDirectory[768];
    if (!pdfResolveOutlineDirectory(identifier,
                                    outlineDirectory,
                                    sizeof(outlineDirectory)))
        return nullptr;

    m_fontFaceLoaded = m_fontFace.load(outlineDirectory);
    if (!m_fontFaceLoaded)
        return nullptr;

    MyError err = loadGlyphCodeMap(font);
    if (err)
        return err;

    if (m_fontFace.transformUsed()) {
        fontTransform = m_fontFace.transform();
        fontTransformUsed = !fontTransform.isIdentity();
    }

    updateCIDEncodingMap();
    return nullptr;
}

MyError FontMapper::prepareTextRun(const uint8_t* renderChunk,
                                   uint32_t length,
                                   uint32_t codeunitBytes,
                                   bool needsPositioning,
                                   bool reverseCID,
                                   PDF::FontRecord* baseFontRecord,
                                   PDF::FontRecord* winAnsiFontRecord,
                                   PreparedRun& run)
{
    run.reset(renderChunk, length, codeunitBytes, baseFontRecord);

    bool utf8Text = codeunitBytes == 1 &&
                    m_simpleEncoding == AcornFont::SimpleEncoding_UTF8;

    // Prefer a simple WinAnsi string when the source can be represented that
    // way. That keeps the PDF output readable and avoids a Type0 font unless
    // the text actually needs one.
    if (codeunitBytes == 1 &&
        (winAnsiFontRecord != nullptr || m_fontFaceLoaded)) {
        MyError err = tryPrepareWinAnsiRun(renderChunk,
                                           length,
                                           utf8Text,
                                           needsPositioning,
                                           winAnsiFontRecord,
                                           run);
        if (err)
            return err;
    }

    // UTF-8 text that cannot use WinAnsi is emitted as Unicode CIDs. This
    // path is only used for unpositioned text, because positioned UTF-8 needs
    // a codepoint-to-byte-span mapping that is not stored yet.
    if (utf8Text &&
        !needsPositioning &&
        run.fontRecord() == baseFontRecord &&
        m_fontFaceLoaded) {
        MyError err = tryPrepareUTF8CIDRun(renderChunk,
                                           length,
                                           reverseCID,
                                           run);
        if (err)
            return err;
    }

    // Byte encodings can still use a CID font if every source byte has a
    // Unicode mapping. The source byte remains the key for glyph lookup.
    if (!utf8Text &&
        codeunitBytes == 1 &&
        run.fontRecord() == baseFontRecord &&
        canUseCIDFallbackString(renderChunk, length)) {
        MyError err = tryPrepareByteCIDRun(renderChunk,
                                           length,
                                           reverseCID,
                                           run);
        if (err)
            return err;
    }

    return nullptr;
}

MyError FontMapper::tryPrepareWinAnsiRun(const uint8_t* renderChunk,
                                         uint32_t length,
                                         bool utf8Text,
                                         bool needsPositioning,
                                         PDF::FontRecord* winAnsiFontRecord,
                                         PreparedRun& run)
{
    if (utf8Text && needsPositioning)
        return nullptr;

    const uint8_t* mappedBytes = renderChunk;
    uint8_t* mappedAlloc = nullptr;
    uint32_t mappedLength = length;
    bool mappable = false;
    MyError err = makeWinAnsiString(renderChunk,
                                    length,
                                    m_simpleEncoding,
                                    utf8Text,
                                    mappedBytes,
                                    mappedAlloc,
                                    mappedLength,
                                    mappable);
    ScopedPtr<uint8_t> mappedAllocPtr;
    mappedAllocPtr.reset(mappedAlloc);
    if (err)
        return err;
    if (!mappable)
        return nullptr;

    if (m_fontFaceLoaded) {
        bool complete = false;
        err = ensureWinAnsiGlyphs(renderChunk,
                                  length,
                                  utf8Text,
                                  complete);
        if (err)
            return err;
        if (!complete)
            return nullptr;
    }

    PDF::FontRecord* fontRecord = m_winAnsiFontRecord;
    if (fontRecord == nullptr)
        fontRecord = winAnsiFontRecord;
    if (fontRecord == nullptr)
        return nullptr;

    if (mappedAllocPtr.get() != nullptr)
        run.setAllocated(mappedAllocPtr.release(), mappedLength, 1, fontRecord);
    else
        run.reset(mappedBytes, mappedLength, 1, fontRecord);

    return nullptr;
}

MyError FontMapper::tryPrepareUTF8CIDRun(const uint8_t* renderChunk,
                                         uint32_t length,
                                         bool reverseCID,
                                         PreparedRun& run)
{
    bool mappable = false;
    MyError err = ensureCIDGlyphs(renderChunk,
                                  length,
                                  true,
                                  mappable);
    if (err)
        return err;
    if (!mappable)
        return nullptr;

    uint8_t* cidAlloc = nullptr;
    uint32_t cidLength = 0;
    err = pdfMakeTextCIDUnits(renderChunk,
                              length,
                              m_simpleEncoding,
                              true,
                              m_cidFontRecord,
                              reverseCID,
                              &cidAlloc,
                              cidLength,
                              mappable);
    ScopedPtr<uint8_t> cidAllocPtr;
    cidAllocPtr.reset(cidAlloc);
    if (err)
        return err;

    if (mappable)
        run.setAllocated(cidAllocPtr.release(), cidLength, 2, m_cidFontRecord);

    return nullptr;
}

MyError FontMapper::tryPrepareByteCIDRun(const uint8_t* renderChunk,
                                         uint32_t length,
                                         bool reverseCID,
                                         PreparedRun& run)
{
    bool complete = false;
    MyError err = ensureCIDGlyphs(renderChunk,
                                  length,
                                  false,
                                  complete);
    if (err)
        return err;
    if (!complete)
        return nullptr;

    uint8_t* cidAlloc = nullptr;
    err = pdfMakeCIDUnits(renderChunk,
                          length,
                          m_unicodeCIDForByte,
                          reverseCID,
                          &cidAlloc);
    ScopedPtr<uint8_t> cidAllocPtr;
    cidAllocPtr.reset(cidAlloc);
    if (err)
        return err;

    run.setAllocated(cidAllocPtr.release(), length * 2, 2, m_cidFontRecord);
    return nullptr;
}

MyError FontMapper::loadGlyphCodeMap(FontHandle font)
{
    m_sourceGlyphs.clear();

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
                if ((err = m_sourceGlyphs.set(i, i)) != nullptr)
                    return err;
            }
            return nullptr;
        }

        if (internalCode >= 0) {
            err = m_sourceGlyphs.set(character, (uint32_t)internalCode);
            if (err != nullptr)
                return err;
        }

        if (nextCharacter < 0)
            return nullptr;
        if ((uint32_t)nextCharacter <= character)
            return nullptr;

        character = (uint32_t)nextCharacter;
    }
}

bool FontMapper::glyphCodeForCharacter(uint32_t character,
                                       uint32_t& glyphCode) const
{
    return m_sourceGlyphs.find(character, glyphCode);
}

MyError FontMapper::registerWinAnsiFont()
{
    if (!m_fontFaceLoaded || m_winAnsiFontRecord != nullptr || m_document == nullptr)
        return nullptr;

    char fontName[96];
    if (!pdfMakeEmbeddedName(fontName,
                             sizeof(fontName),
                             "PDRW",
                             m_fontFace.resolvedDirectory()))
        return nullptr;

    Utils::String name;
    if (!name.init(fontName))
        return MyError::OOM();

    MyError err = m_document->registerDynamicType1CFont(name,
                                                        PDF::FontEncoding_WinAnsi,
                                                        m_winAnsiFontRecord);
    if (err)
        return err;

    return nullptr;
}

MyError FontMapper::registerCIDFallbackFont()
{
    if (!m_fontFaceLoaded || m_cidFontRecord != nullptr || m_document == nullptr)
        return nullptr;

    char fontName[96];
    if (!pdfMakeEmbeddedName(fontName,
                             sizeof(fontName),
                             "PDRU",
                             m_fontFace.resolvedDirectory()))
        return nullptr;

    Utils::String name;
    if (!name.init(fontName))
        return MyError::OOM();

    MyError err = m_document->registerDynamicCIDType0CFont(name,
                                                           m_cidFontRecord);
    if (err)
        return err;

    return nullptr;
}

MyError FontMapper::ensureWinAnsiGlyphs(const uint8_t* bytes,
                                        uint32_t length,
                                        bool utf8Text,
                                        bool& complete)
{
    complete = false;
    if (!m_fontFaceLoaded)
        return nullptr;

    if (m_winAnsiFontRecord == nullptr) {
        MyError err = registerWinAnsiFont();
        if (err)
            return err;
    }
    if (m_winAnsiFontRecord == nullptr)
        return nullptr;

    if (!utf8Text && !pdfSimpleEncodingIsAcornLatin(m_simpleEncoding))
        return nullptr;

    TextReader reader(bytes, length, m_simpleEncoding, utf8Text);
    DecodedCodepoint codepoint;
    while (reader.next(codepoint)) {
        if (!codepoint.hasWinAnsi)
            return nullptr;

        uint8_t winAnsi = codepoint.winAnsi;
        if (m_winAnsiFontRecord->contains(winAnsi))
            continue;

        const char* glyphName = pdfWinAnsiGlyphName(winAnsi);
        if (glyphName == nullptr)
            return nullptr;

        uint16_t sid = (uint16_t)(391 + m_winAnsiFontRecord->subset().glyphCount());
        if (winAnsi == 32 || winAnsi == 160) {
            if (!pdfAddBlankGlyphToSubset(m_fontFace,
                                           32,
                                           winAnsi,
                                           glyphName,
                                           sid,
                                           m_winAnsiFontRecord->subset()))
                return nullptr;
        } else {
            uint32_t glyphCode = 0;
            if (!glyphCodeForCharacter(codepoint.character, glyphCode))
                return nullptr;

            if (!pdfAddGlyphToSubset(m_fontFace,
                                     glyphCode,
                                     winAnsi,
                                     glyphName,
                                     sid,
                                     m_winAnsiFontRecord->subset()))
                return nullptr;
        }
    }

    complete = true;
    return nullptr;
}

MyError FontMapper::ensureCIDGlyphs(const uint8_t* bytes,
                                    uint32_t length,
                                    bool utf8Text,
                                    bool& complete)
{
    complete = false;
    if (!m_fontFaceLoaded)
        return nullptr;

    if (m_cidFontRecord == nullptr) {
        MyError err = registerCIDFallbackFont();
        if (err)
            return err;
    }
    if (m_cidFontRecord == nullptr)
        return nullptr;

    if (!utf8Text && !pdfSimpleEncodingIsAcornLatin(m_simpleEncoding))
        return nullptr;

    TextReader reader(bytes, length, m_simpleEncoding, utf8Text);
    DecodedCodepoint codepoint;
    while (reader.next(codepoint)) {
        if (!codepoint.hasUnicode ||
            codepoint.unicode == 0 ||
            codepoint.unicode > 0xffff)
            return nullptr;

        uint32_t unicode = codepoint.unicode;
        uint16_t cid = (uint16_t)unicode;
        if (m_cidFontRecord->contains(cid))
            continue;

        if (unicode == 32 || unicode == 160) {
            if (!pdfAddBlankGlyphToCIDSubset(m_fontFace,
                                             32,
                                             cid,
                                             unicode,
                                             m_cidFontRecord->subset()))
                return nullptr;
        } else {
            uint32_t glyphCode = 0;
            if (!glyphCodeForCharacter(codepoint.character, glyphCode))
                return nullptr;

            if (!pdfAddGlyphToCIDSubset(m_fontFace,
                                        glyphCode,
                                        cid,
                                        unicode,
                                        m_cidFontRecord->subset()))
                return nullptr;
        }
    }

    complete = true;
    return nullptr;
}

void FontMapper::updateCIDEncodingMap()
{
    m_unicodeCIDForByte.clear();

    if (!pdfSimpleEncodingIsAcornLatin(m_simpleEncoding))
        return;

    for (uint32_t sourceCode = 1; sourceCode < 256; ++sourceCode) {
        uint32_t unicode = 0;
        if (!AcornFont::mapAcornLatinToUnicode(m_simpleEncoding,
                                               (uint8_t)sourceCode,
                                               unicode))
            continue;
        if (unicode == 0 || unicode > 0xffff)
            continue;

        m_unicodeCIDForByte.set((uint8_t)sourceCode, (uint16_t)unicode);
    }
}

bool FontMapper::canUseCIDFallbackString(const uint8_t* bytes,
                                         uint32_t length) const
{
    if (!m_fontFaceLoaded)
        return false;

    for (uint32_t i = 0; i < length; ++i) {
        if (!m_unicodeCIDForByte.contains(bytes[i]))
            return false;
    }

    return true;
}

} // namespace PDFText
