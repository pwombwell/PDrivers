#include "Core/PDriver.h"

#include "Encoding.h"

#include "FileReader.h"

#include "RLibX/Utils/ScopedPtr.h"
#include "RLibX/Utils/StringView.h"

#ifdef __CC_NORCROFT
#include "swis.h"
#else
#include <stdlib.h>
#endif

#include <stdio.h>
#include <string.h>

namespace AcornFont {

#ifdef __CC_NORCROFT
#define ENCODING_SEPARATOR '.'
#else
#define ENCODING_SEPARATOR '/'
#endif

struct GlyphUnicodeName
{
    const char* name;
    uint32_t    length;
    uint32_t    unicode;
};

#define GLYPH_ENTRY(name, unicode) { name, sizeof(name) - 1, unicode }

static const GlyphUnicodeName s_glyphUnicodeNames[] =
{
    GLYPH_ENTRY("space", 0x0020), GLYPH_ENTRY("exclam", 0x0021), GLYPH_ENTRY("quotedbl", 0x0022),
    GLYPH_ENTRY("numbersign", 0x0023), GLYPH_ENTRY("dollar", 0x0024), GLYPH_ENTRY("percent", 0x0025),
    GLYPH_ENTRY("ampersand", 0x0026), GLYPH_ENTRY("quotesingle", 0x0027), GLYPH_ENTRY("parenleft", 0x0028),
    GLYPH_ENTRY("parenright", 0x0029), GLYPH_ENTRY("asterisk", 0x002a), GLYPH_ENTRY("plus", 0x002b),
    GLYPH_ENTRY("comma", 0x002c), GLYPH_ENTRY("hyphen", 0x002d), GLYPH_ENTRY("minus", 0x2212),
    GLYPH_ENTRY("period", 0x002e), GLYPH_ENTRY("slash", 0x002f), GLYPH_ENTRY("zero", 0x0030),
    GLYPH_ENTRY("one", 0x0031), GLYPH_ENTRY("two", 0x0032), GLYPH_ENTRY("three", 0x0033),
    GLYPH_ENTRY("four", 0x0034), GLYPH_ENTRY("five", 0x0035), GLYPH_ENTRY("six", 0x0036),
    GLYPH_ENTRY("seven", 0x0037), GLYPH_ENTRY("eight", 0x0038), GLYPH_ENTRY("nine", 0x0039),
    GLYPH_ENTRY("colon", 0x003a), GLYPH_ENTRY("semicolon", 0x003b), GLYPH_ENTRY("less", 0x003c),
    GLYPH_ENTRY("equal", 0x003d), GLYPH_ENTRY("greater", 0x003e), GLYPH_ENTRY("question", 0x003f),
    GLYPH_ENTRY("at", 0x0040), GLYPH_ENTRY("bracketleft", 0x005b), GLYPH_ENTRY("backslash", 0x005c),
    GLYPH_ENTRY("bracketright", 0x005d), GLYPH_ENTRY("asciicircum", 0x005e),
    GLYPH_ENTRY("circumflex", 0x005e), GLYPH_ENTRY("underscore", 0x005f), GLYPH_ENTRY("grave", 0x0060),
    GLYPH_ENTRY("braceleft", 0x007b), GLYPH_ENTRY("bar", 0x007c), GLYPH_ENTRY("braceright", 0x007d),
    GLYPH_ENTRY("asciitilde", 0x007e), GLYPH_ENTRY("tilde", 0x007e),

    GLYPH_ENTRY("Euro", 0x20ac), GLYPH_ENTRY("bullet", 0x2022), GLYPH_ENTRY("ellipsis", 0x2026),
    GLYPH_ENTRY("dagger", 0x2020), GLYPH_ENTRY("daggerdbl", 0x2021), GLYPH_ENTRY("perthousand", 0x2030),
    GLYPH_ENTRY("quoteleft", 0x2018), GLYPH_ENTRY("quoteright", 0x2019),
    GLYPH_ENTRY("quotesinglbase", 0x201a), GLYPH_ENTRY("quotedblleft", 0x201c),
    GLYPH_ENTRY("quotedblright", 0x201d), GLYPH_ENTRY("quotedblbase", 0x201e),
    GLYPH_ENTRY("endash", 0x2013), GLYPH_ENTRY("emdash", 0x2014), GLYPH_ENTRY("trademark", 0x2122),
    GLYPH_ENTRY("fi", 0xfb01), GLYPH_ENTRY("fl", 0xfb02), GLYPH_ENTRY("OE", 0x0152), GLYPH_ENTRY("oe", 0x0153),
    GLYPH_ENTRY("Scaron", 0x0160), GLYPH_ENTRY("scaron", 0x0161), GLYPH_ENTRY("Ydieresis", 0x0178),
    GLYPH_ENTRY("Zcaron", 0x017d), GLYPH_ENTRY("zcaron", 0x017e), GLYPH_ENTRY("florin", 0x0192),

    GLYPH_ENTRY("exclamdown", 0x00a1), GLYPH_ENTRY("cent", 0x00a2), GLYPH_ENTRY("sterling", 0x00a3),
    GLYPH_ENTRY("currency", 0x00a4), GLYPH_ENTRY("yen", 0x00a5), GLYPH_ENTRY("brokenbar", 0x00a6),
    GLYPH_ENTRY("section", 0x00a7), GLYPH_ENTRY("dieresis", 0x00a8), GLYPH_ENTRY("copyright", 0x00a9),
    GLYPH_ENTRY("ordfeminine", 0x00aa), GLYPH_ENTRY("guillemotleft", 0x00ab),
    GLYPH_ENTRY("logicalnot", 0x00ac), GLYPH_ENTRY("registered", 0x00ae), GLYPH_ENTRY("macron", 0x00af),
    GLYPH_ENTRY("degree", 0x00b0), GLYPH_ENTRY("plusminus", 0x00b1), GLYPH_ENTRY("twosuperior", 0x00b2),
    GLYPH_ENTRY("threesuperior", 0x00b3), GLYPH_ENTRY("acute", 0x00b4), GLYPH_ENTRY("mu", 0x00b5),
    GLYPH_ENTRY("paragraph", 0x00b6), GLYPH_ENTRY("periodcentered", 0x00b7),
    GLYPH_ENTRY("cedilla", 0x00b8), GLYPH_ENTRY("onesuperior", 0x00b9),
    GLYPH_ENTRY("ordmasculine", 0x00ba), GLYPH_ENTRY("guillemotright", 0x00bb),
    GLYPH_ENTRY("onequarter", 0x00bc), GLYPH_ENTRY("onehalf", 0x00bd),
    GLYPH_ENTRY("threequarters", 0x00be), GLYPH_ENTRY("questiondown", 0x00bf),
    GLYPH_ENTRY("Agrave", 0x00c0), GLYPH_ENTRY("Aacute", 0x00c1), GLYPH_ENTRY("Acircumflex", 0x00c2),
    GLYPH_ENTRY("Atilde", 0x00c3), GLYPH_ENTRY("Adieresis", 0x00c4), GLYPH_ENTRY("Aring", 0x00c5),
    GLYPH_ENTRY("AE", 0x00c6), GLYPH_ENTRY("Ccedilla", 0x00c7), GLYPH_ENTRY("Egrave", 0x00c8),
    GLYPH_ENTRY("Eacute", 0x00c9), GLYPH_ENTRY("Ecircumflex", 0x00ca), GLYPH_ENTRY("Edieresis", 0x00cb),
    GLYPH_ENTRY("Igrave", 0x00cc), GLYPH_ENTRY("Iacute", 0x00cd), GLYPH_ENTRY("Icircumflex", 0x00ce),
    GLYPH_ENTRY("Idieresis", 0x00cf), GLYPH_ENTRY("Eth", 0x00d0), GLYPH_ENTRY("Ntilde", 0x00d1),
    GLYPH_ENTRY("Ograve", 0x00d2), GLYPH_ENTRY("Oacute", 0x00d3), GLYPH_ENTRY("Ocircumflex", 0x00d4),
    GLYPH_ENTRY("Otilde", 0x00d5), GLYPH_ENTRY("Odieresis", 0x00d6), GLYPH_ENTRY("multiply", 0x00d7),
    GLYPH_ENTRY("Oslash", 0x00d8), GLYPH_ENTRY("Ugrave", 0x00d9), GLYPH_ENTRY("Uacute", 0x00da),
    GLYPH_ENTRY("Ucircumflex", 0x00db), GLYPH_ENTRY("Udieresis", 0x00dc), GLYPH_ENTRY("Yacute", 0x00dd),
    GLYPH_ENTRY("Thorn", 0x00de), GLYPH_ENTRY("germandbls", 0x00df), GLYPH_ENTRY("agrave", 0x00e0),
    GLYPH_ENTRY("aacute", 0x00e1), GLYPH_ENTRY("acircumflex", 0x00e2), GLYPH_ENTRY("atilde", 0x00e3),
    GLYPH_ENTRY("adieresis", 0x00e4), GLYPH_ENTRY("aring", 0x00e5), GLYPH_ENTRY("ae", 0x00e6),
    GLYPH_ENTRY("ccedilla", 0x00e7), GLYPH_ENTRY("egrave", 0x00e8), GLYPH_ENTRY("eacute", 0x00e9),
    GLYPH_ENTRY("ecircumflex", 0x00ea), GLYPH_ENTRY("edieresis", 0x00eb), GLYPH_ENTRY("igrave", 0x00ec),
    GLYPH_ENTRY("iacute", 0x00ed), GLYPH_ENTRY("icircumflex", 0x00ee), GLYPH_ENTRY("idieresis", 0x00ef),
    GLYPH_ENTRY("eth", 0x00f0), GLYPH_ENTRY("ntilde", 0x00f1), GLYPH_ENTRY("ograve", 0x00f2),
    GLYPH_ENTRY("oacute", 0x00f3), GLYPH_ENTRY("ocircumflex", 0x00f4), GLYPH_ENTRY("otilde", 0x00f5),
    GLYPH_ENTRY("odieresis", 0x00f6), GLYPH_ENTRY("divide", 0x00f7), GLYPH_ENTRY("oslash", 0x00f8),
    GLYPH_ENTRY("ugrave", 0x00f9), GLYPH_ENTRY("uacute", 0x00fa), GLYPH_ENTRY("ucircumflex", 0x00fb),
    GLYPH_ENTRY("udieresis", 0x00fc), GLYPH_ENTRY("yacute", 0x00fd), GLYPH_ENTRY("thorn", 0x00fe),
    GLYPH_ENTRY("ydieresis", 0x00ff),

    GLYPH_ENTRY("Alpha", 0x0391), GLYPH_ENTRY("Beta", 0x0392), GLYPH_ENTRY("Gamma", 0x0393),
    GLYPH_ENTRY("Delta", 0x0394), GLYPH_ENTRY("Epsilon", 0x0395), GLYPH_ENTRY("Zeta", 0x0396),
    GLYPH_ENTRY("Eta", 0x0397), GLYPH_ENTRY("Theta", 0x0398), GLYPH_ENTRY("Iota", 0x0399),
    GLYPH_ENTRY("Kappa", 0x039a), GLYPH_ENTRY("Lambda", 0x039b), GLYPH_ENTRY("Mu", 0x039c),
    GLYPH_ENTRY("Nu", 0x039d), GLYPH_ENTRY("Xi", 0x039e), GLYPH_ENTRY("Omicron", 0x039f),
    GLYPH_ENTRY("Pi", 0x03a0), GLYPH_ENTRY("Rho", 0x03a1), GLYPH_ENTRY("Sigma", 0x03a3),
    GLYPH_ENTRY("Tau", 0x03a4), GLYPH_ENTRY("Upsilon", 0x03a5), GLYPH_ENTRY("Phi", 0x03a6),
    GLYPH_ENTRY("Chi", 0x03a7), GLYPH_ENTRY("Psi", 0x03a8), GLYPH_ENTRY("Omega", 0x03a9),
    GLYPH_ENTRY("alpha", 0x03b1), GLYPH_ENTRY("beta", 0x03b2), GLYPH_ENTRY("gamma", 0x03b3),
    GLYPH_ENTRY("delta", 0x03b4), GLYPH_ENTRY("epsilon", 0x03b5), GLYPH_ENTRY("zeta", 0x03b6),
    GLYPH_ENTRY("eta", 0x03b7), GLYPH_ENTRY("theta", 0x03b8), GLYPH_ENTRY("iota", 0x03b9),
    GLYPH_ENTRY("kappa", 0x03ba), GLYPH_ENTRY("lambda", 0x03bb), GLYPH_ENTRY("nu", 0x03bd),
    GLYPH_ENTRY("xi", 0x03be), GLYPH_ENTRY("omicron", 0x03bf), GLYPH_ENTRY("pi", 0x03c0),
    GLYPH_ENTRY("rho", 0x03c1), GLYPH_ENTRY("sigma", 0x03c3), GLYPH_ENTRY("tau", 0x03c4),
    GLYPH_ENTRY("upsilon", 0x03c5), GLYPH_ENTRY("phi", 0x03c6), GLYPH_ENTRY("chi", 0x03c7),
    GLYPH_ENTRY("psi", 0x03c8), GLYPH_ENTRY("omega", 0x03c9), GLYPH_ENTRY("theta1", 0x03d1),
    GLYPH_ENTRY("phi1", 0x03d5), GLYPH_ENTRY("omega1", 0x03d6), GLYPH_ENTRY("sigma1", 0x03c2),

    GLYPH_ENTRY("universal", 0x2200), GLYPH_ENTRY("existential", 0x2203),
    GLYPH_ENTRY("suchthat", 0x220b), GLYPH_ENTRY("asteriskmath", 0x2217),
    GLYPH_ENTRY("congruent", 0x2245), GLYPH_ENTRY("therefore", 0x2234),
    GLYPH_ENTRY("perpendicular", 0x22a5), GLYPH_ENTRY("radicalex", 0xf8e5),
    GLYPH_ENTRY("similar", 0x223c), GLYPH_ENTRY("Upsilon1", 0x03d2), GLYPH_ENTRY("minute", 0x2032),
    GLYPH_ENTRY("second", 0x2033), GLYPH_ENTRY("lessequal", 0x2264), GLYPH_ENTRY("greaterequal", 0x2265),
    GLYPH_ENTRY("fraction", 0x2044), GLYPH_ENTRY("infinity", 0x221e), GLYPH_ENTRY("club", 0x2663),
    GLYPH_ENTRY("diamond", 0x2666), GLYPH_ENTRY("heart", 0x2665), GLYPH_ENTRY("spade", 0x2660),
    GLYPH_ENTRY("arrowboth", 0x2194), GLYPH_ENTRY("arrowleft", 0x2190), GLYPH_ENTRY("arrowup", 0x2191),
    GLYPH_ENTRY("arrowright", 0x2192), GLYPH_ENTRY("arrowdown", 0x2193), GLYPH_ENTRY("proportional", 0x221d),
    GLYPH_ENTRY("partialdiff", 0x2202), GLYPH_ENTRY("notequal", 0x2260), GLYPH_ENTRY("equivalence", 0x2261),
    GLYPH_ENTRY("approxequal", 0x2248), GLYPH_ENTRY("arrowvertex", 0xf8e6),
    GLYPH_ENTRY("arrowhorizex", 0xf8e7), GLYPH_ENTRY("carriagereturn", 0x21b5),
    GLYPH_ENTRY("aleph", 0x2135), GLYPH_ENTRY("Ifraktur", 0x2111), GLYPH_ENTRY("Rfraktur", 0x211c),
    GLYPH_ENTRY("weierstrass", 0x2118), GLYPH_ENTRY("circlemultiply", 0x2297),
    GLYPH_ENTRY("circleplus", 0x2295), GLYPH_ENTRY("emptyset", 0x2205), GLYPH_ENTRY("intersection", 0x2229),
    GLYPH_ENTRY("union", 0x222a), GLYPH_ENTRY("propersuperset", 0x2283),
    GLYPH_ENTRY("reflexsuperset", 0x2287), GLYPH_ENTRY("notsubset", 0x2284),
    GLYPH_ENTRY("propersubset", 0x2282), GLYPH_ENTRY("reflexsubset", 0x2286),
    GLYPH_ENTRY("element", 0x2208), GLYPH_ENTRY("notelement", 0x2209), GLYPH_ENTRY("angle", 0x2220),
    GLYPH_ENTRY("gradient", 0x2207), GLYPH_ENTRY("registerserif", 0xf6da),
    GLYPH_ENTRY("copyrightserif", 0xf6d9), GLYPH_ENTRY("trademarkserif", 0xf6db),
    GLYPH_ENTRY("product", 0x220f), GLYPH_ENTRY("radical", 0x221a), GLYPH_ENTRY("dotmath", 0x22c5),
    GLYPH_ENTRY("logicaland", 0x2227), GLYPH_ENTRY("logicalor", 0x2228),
    GLYPH_ENTRY("arrowdblboth", 0x21d4), GLYPH_ENTRY("arrowdblleft", 0x21d0),
    GLYPH_ENTRY("arrowdblup", 0x21d1), GLYPH_ENTRY("arrowdblright", 0x21d2),
    GLYPH_ENTRY("arrowdbldown", 0x21d3), GLYPH_ENTRY("lozenge", 0x25ca),
    GLYPH_ENTRY("angleleft", 0x2329), GLYPH_ENTRY("angleright", 0x232a),
    GLYPH_ENTRY("registersans", 0xf8e8), GLYPH_ENTRY("copyrightsans", 0xf8e9),
    GLYPH_ENTRY("trademarksans", 0xf8ea), GLYPH_ENTRY("summation", 0x2211),
    GLYPH_ENTRY("integral", 0x222b)
};

#undef GLYPH_ENTRY

static bool fileExists(const char* path)
{
    FileReader file;
    return file.open(path);
}

static bool appendPathComponent(char* out,
                                uint32_t outSize,
                                uint32_t& pos,
                                const char* component,
                                uint32_t componentLength)
{
    if (componentLength == 0)
        return true;

    if (pos != 0 && out[pos - 1] != ENCODING_SEPARATOR) {
        if (pos + 1 >= outSize)
            return false;
        out[pos++] = ENCODING_SEPARATOR;
    }

    for (uint32_t i = 0; i < componentLength; ++i) {
        char c = component[i];
        if (c == '.')
            c = ENCODING_SEPARATOR;
        if (pos + 1 >= outSize)
            return false;
        out[pos++] = c;
    }

    out[pos] = '\0';
    return true;
}

static bool makePath(char* out,
                     uint32_t outSize,
                     const char* directory,
                     const char* leaf)
{
    if (outSize == 0)
        return false;

    uint32_t directoryLength = (uint32_t)strlen(directory);
    if (directoryLength + 1 > outSize)
        return false;

    memcpy(out, directory, directoryLength);
    out[directoryLength] = '\0';

    uint32_t pos = directoryLength;
    return appendPathComponent(out,
                               outSize,
                               pos,
                               leaf,
                               (uint32_t)strlen(leaf));
}

static bool copyEncodingField(const Font::Identifier& identifier,
                              char* out,
                              uint32_t outSize)
{
    Utils::StringView encoding = identifier.findField(Font::Identifier::Field_Encoding);
    if (encoding.isNull() || encoding.empty() || encoding.length() + 1 > outSize)
        return false;

    memcpy(out, encoding.data(), encoding.length());
    out[encoding.length()] = '\0';
    return true;
}

static bool isLatinIdentifier(const Font::Identifier& identifier)
{
    return identifier.fieldEqualsAscii(Font::Identifier::Field_Encoding, "Latin1") ||
           identifier.fieldEqualsAscii(Font::Identifier::Field_Encoding, "Latin2") ||
           identifier.fieldEqualsAscii(Font::Identifier::Field_Encoding, "Latin3") ||
           identifier.fieldEqualsAscii(Font::Identifier::Field_Encoding, "Latin4") ||
           identifier.fieldEqualsAscii(Font::Identifier::Field_Encoding, "Latin5") ||
           identifier.fieldEqualsAscii(Font::Identifier::Field_Encoding, "Latin6") ||
           identifier.fieldEqualsAscii(Font::Identifier::Field_Encoding, "Latin7") ||
           identifier.fieldEqualsAscii(Font::Identifier::Field_Encoding, "Latin8") ||
           identifier.fieldEqualsAscii(Font::Identifier::Field_Encoding, "Latin9") ||
           identifier.fieldEqualsAscii(Font::Identifier::Field_Encoding, "Latin10");
}

#ifndef __CC_NORCROFT
static bool findHostEncodingFile(const Font::Identifier& identifier,
                                 const char* fontDirectory,
                                 char* path,
                                 uint32_t pathSize)
{
    if (fontDirectory != nullptr &&
        makePath(path, pathSize, fontDirectory, "Encoding") &&
        fileExists(path))
        return true;

    char encoding[64];
    if (!copyEncodingField(identifier, encoding, sizeof(encoding)))
        return false;

    const char* root = getenv("PDRIVERPDF_FONT_ROOT");
    if (root == nullptr)
        root = getenv("PDF_FONT_ROOT");
    if (root == nullptr)
        root = "Resources:$.Fonts.";

    char encodings[768];
    if (!makePath(encodings, sizeof(encodings), root, "Encodings"))
        return false;

    return makePath(path, pathSize, encodings, encoding) && fileExists(path);
}
#endif

#ifdef __CC_NORCROFT
static bool readEncodingFilename(FontHandle font, char* path, uint32_t pathSize)
{
    if (font == 0 || pathSize == 0)
        return false;

    path[0] = '\0';
    char* end = path;
    uint32_t remaining = pathSize;
    MyError err = _swix(Font_ReadEncodingFilename, _INR(0, 2) | _OUTR(1, 2),
                        font,
                        path,
                        pathSize,
                        &end,
                        &remaining);
    if (err != nullptr)
        return false;

    path[pathSize - 1] = '\0';
    return path[0] != '\0';
}
#else
static bool readEncodingFilename(FontHandle font, char* path, uint32_t pathSize)
{
    (void)font;
    (void)path;
    (void)pathSize;
    return false;
}
#endif

static bool isDelimiter(char c)
{
    return c == 0 ||
           c <= ' ' ||
           c == '(' ||
           c == ')' ||
           c == '<' ||
           c == '>' ||
           c == '[' ||
           c == ']' ||
           c == '{' ||
           c == '}' ||
           c == '/' ||
           c == '%' ||
           c == '#';
}

static int hexDigit(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

static bool parseHex(const char* text,
                     uint32_t length,
                     uint32_t& value)
{
    if (length == 0)
        return false;

    uint32_t result = 0;
    for (uint32_t i = 0; i < length; ++i) {
        int digit = hexDigit(text[i]);
        if (digit < 0)
            return false;
        result = (result << 4) | (uint32_t)digit;
    }

    value = result;
    return true;
}

static bool glyphNameEquals(const char* name,
                            uint32_t length,
                            const GlyphUnicodeName& candidate)
{
    return candidate.length == length &&
           memcmp(name, candidate.name, length) == 0;
}

#define GLYPH_EQUALS_LITERAL(name, length, candidate) \
    ((length) == sizeof(candidate) - 1 && memcmp((name), (candidate), sizeof(candidate) - 1) == 0)

static bool glyphNameToUnicodeRaw(const char* name,
                                  uint32_t length,
                                  uint32_t& unicode)
{
    if (length == 1 &&
        ((name[0] >= 'A' && name[0] <= 'Z') ||
         (name[0] >= 'a' && name[0] <= 'z'))) {
        unicode = (uint8_t)name[0];
        return true;
    }

    if (length > 3 &&
        name[0] == 'u' &&
        name[1] == 'n' &&
        name[2] == 'i' &&
        ((length - 3) % 4) == 0) {
        return parseHex(name + 3, 4, unicode);
    }

    if (length >= 5 && length <= 7 && name[0] == 'u')
        return parseHex(name + 1, length - 1, unicode);

    for (uint32_t i = 0; i < sizeof(s_glyphUnicodeNames) / sizeof(s_glyphUnicodeNames[0]); ++i) {
        if (glyphNameEquals(name, length, s_glyphUnicodeNames[i])) {
            unicode = s_glyphUnicodeNames[i].unicode;
            return true;
        }
    }

    return false;
}

static bool glyphNameToUnicode(const char* name,
                               uint32_t length,
                               uint32_t& unicode)
{
    if (length == 0 || GLYPH_EQUALS_LITERAL(name, length, ".notdef"))
        return false;

    if (glyphNameToUnicodeRaw(name, length, unicode))
        return true;

    for (uint32_t i = 0; i < length; ++i) {
        if (name[i] == '.')
            return glyphNameToUnicodeRaw(name, i, unicode);
    }

    return false;
}

static void skipLine(const char*& ptr)
{
    while (*ptr != '\0' && *ptr != '\n' && *ptr != '\r')
        ++ptr;
}

static void skipWhitespace(const char*& ptr)
{
    while (*ptr != '\0' && *ptr <= ' ')
        ++ptr;
}

static bool parseSparseLine(const char* line,
                            uint32_t& character,
                            const char*& name,
                            uint32_t& nameLength)
{
    const char* fields[4] = { nullptr, nullptr, nullptr, nullptr };
    uint32_t lengths[4] = { 0, 0, 0, 0 };
    uint32_t count = 0;

    const char* ptr = line;
    while (*ptr != '\0' && *ptr != '\n' && *ptr != '\r' && count < 4) {
        fields[count] = ptr;
        while (*ptr != '\0' && *ptr != ';' && *ptr != '\n' && *ptr != '\r')
            ++ptr;
        lengths[count] = (uint32_t)(ptr - fields[count]);
        ++count;
        if (*ptr != ';')
            break;
        ++ptr;
    }

    if (count < 2)
        return false;

    uint32_t codeField = lengths[0] >= 4 ? 0 : 1;
    if (codeField + 1 >= count)
        return false;
    if (!parseHex(fields[codeField], lengths[codeField], character))
        return false;

    name = fields[codeField + 1];
    nameLength = lengths[codeField + 1];
    return true;
}

EncodingMap::EncodingMap()
    : m_utf8(false)
    , m_loaded(false)
{
    clear();
}

void EncodingMap::clear()
{
    m_utf8 = false;
    m_loaded = false;
    for (uint32_t i = 0; i < 256; ++i) {
        m_byteValid[i] = false;
        m_byteUnicode[i] = 0;
    }
    m_sparseUnicode.clear();
}

bool EncodingMap::load(FontHandle font,
                       const Font::Identifier& identifier,
                       const char* fontDirectory)
{
    clear();
    m_utf8 = identifier.fieldEqualsAscii(Font::Identifier::Field_Encoding, "UTF8");
    if (m_utf8) {
        m_loaded = true;
        return true;
    }

    char path[768];
    if (readEncodingFilename(font, path, sizeof(path)) && loadFile(path))
        return true;

#ifndef __CC_NORCROFT
    if (findHostEncodingFile(identifier, fontDirectory, path, sizeof(path)) &&
        loadFile(path))
        return true;
#else
    (void)identifier;
    (void)fontDirectory;
#endif

    if (identifier.findField(Font::Identifier::Field_Encoding).isNull() ||
        isLatinIdentifier(identifier)) {
        for (uint32_t code = 32; code < 127; ++code) {
            if (!set(code, code))
                return false;
        }

        for (uint32_t code = 160; code < 256; ++code) {
            if (!set(code, code))
                return false;
        }

        m_loaded = true;
        return true;
    }

    return false;
}

bool EncodingMap::unicodeForCharacter(uint32_t character, uint32_t& unicode) const
{
    if (m_utf8) {
        unicode = character;
        return character != 0 && character <= 0x10ffff;
    }

    if (character < 256) {
        if (!m_byteValid[character])
            return false;

        unicode = m_byteUnicode[character];
        return true;
    }

    return m_sparseUnicode.find(character, unicode);
}

bool EncodingMap::set(uint32_t character, uint32_t unicode)
{
    if (unicode == 0 || unicode > 0x10ffff)
        return true;

    if (character < 256) {
        m_byteValid[character] = true;
        m_byteUnicode[character] = unicode;
        return true;
    }

    return m_sparseUnicode.set(character, unicode);
}

bool EncodingMap::loadFile(const char* path)
{
    FileReader file;
    if (!file.open(path))
        return false;

    ScopedPtr<char> bytes;
    if (!bytes.allocate(file.length() + 1))
        return false;

    if (!file.read(bytes.get(), file.length()))
        return false;
    bytes[file.length()] = '\0';

    uint32_t nextCharacter = 0;
    const char* ptr = bytes.get();
    while (*ptr != '\0') {
        skipWhitespace(ptr);
        if (*ptr == '\0')
            break;

        if (*ptr == '%' || *ptr == '#') {
            skipLine(ptr);
            continue;
        }

        if (*ptr == '/') {
            ++ptr;
            const char* name = ptr;
            while (!isDelimiter(*ptr))
                ++ptr;

            uint32_t unicode = 0;
            uint32_t nameLength = (uint32_t)(ptr - name);
            if (glyphNameToUnicode(name, nameLength, unicode)) {
                if (GLYPH_EQUALS_LITERAL(name, nameLength, "mu") && nextCharacter != 181)
                    unicode = 0x03bc;
                if (!set(nextCharacter, unicode))
                    return false;
            }
            ++nextCharacter;
            continue;
        }

        const char* line = ptr;
        uint32_t character = 0;
        const char* name = nullptr;
        uint32_t nameLength = 0;
        if (parseSparseLine(line, character, name, nameLength)) {
            uint32_t unicode = character;
            (void)glyphNameToUnicode(name, nameLength, unicode);
            if (!set(character, unicode))
                return false;
        }

        skipLine(ptr);
    }

    m_loaded = true;
    return true;
}

#undef GLYPH_EQUALS_LITERAL

SimpleEncoding simpleEncodingForIdentifier(const Font::Identifier& id)
{
    if (id.fieldEqualsAscii(Font::Identifier::Field_Encoding, "UTF8"))
        return SimpleEncoding_UTF8;

    return SimpleEncoding_None;
}

} // namespace AcornFont
