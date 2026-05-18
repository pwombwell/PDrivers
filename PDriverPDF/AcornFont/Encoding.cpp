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
    uint32_t    unicode;
};

static const GlyphUnicodeName s_glyphUnicodeNames[] =
{
    { "space", 0x0020 }, { "exclam", 0x0021 }, { "quotedbl", 0x0022 },
    { "numbersign", 0x0023 }, { "dollar", 0x0024 }, { "percent", 0x0025 },
    { "ampersand", 0x0026 }, { "quotesingle", 0x0027 }, { "parenleft", 0x0028 },
    { "parenright", 0x0029 }, { "asterisk", 0x002a }, { "plus", 0x002b },
    { "comma", 0x002c }, { "hyphen", 0x002d }, { "minus", 0x2212 },
    { "period", 0x002e }, { "slash", 0x002f }, { "zero", 0x0030 },
    { "one", 0x0031 }, { "two", 0x0032 }, { "three", 0x0033 },
    { "four", 0x0034 }, { "five", 0x0035 }, { "six", 0x0036 },
    { "seven", 0x0037 }, { "eight", 0x0038 }, { "nine", 0x0039 },
    { "colon", 0x003a }, { "semicolon", 0x003b }, { "less", 0x003c },
    { "equal", 0x003d }, { "greater", 0x003e }, { "question", 0x003f },
    { "at", 0x0040 }, { "bracketleft", 0x005b }, { "backslash", 0x005c },
    { "bracketright", 0x005d }, { "asciicircum", 0x005e },
    { "circumflex", 0x005e }, { "underscore", 0x005f }, { "grave", 0x0060 },
    { "braceleft", 0x007b }, { "bar", 0x007c }, { "braceright", 0x007d },
    { "asciitilde", 0x007e }, { "tilde", 0x007e },

    { "Euro", 0x20ac }, { "bullet", 0x2022 }, { "ellipsis", 0x2026 },
    { "dagger", 0x2020 }, { "daggerdbl", 0x2021 }, { "perthousand", 0x2030 },
    { "quoteleft", 0x2018 }, { "quoteright", 0x2019 },
    { "quotesinglbase", 0x201a }, { "quotedblleft", 0x201c },
    { "quotedblright", 0x201d }, { "quotedblbase", 0x201e },
    { "endash", 0x2013 }, { "emdash", 0x2014 }, { "trademark", 0x2122 },
    { "fi", 0xfb01 }, { "fl", 0xfb02 }, { "OE", 0x0152 }, { "oe", 0x0153 },
    { "Scaron", 0x0160 }, { "scaron", 0x0161 }, { "Ydieresis", 0x0178 },
    { "Zcaron", 0x017d }, { "zcaron", 0x017e }, { "florin", 0x0192 },

    { "exclamdown", 0x00a1 }, { "cent", 0x00a2 }, { "sterling", 0x00a3 },
    { "currency", 0x00a4 }, { "yen", 0x00a5 }, { "brokenbar", 0x00a6 },
    { "section", 0x00a7 }, { "dieresis", 0x00a8 }, { "copyright", 0x00a9 },
    { "ordfeminine", 0x00aa }, { "guillemotleft", 0x00ab },
    { "logicalnot", 0x00ac }, { "registered", 0x00ae }, { "macron", 0x00af },
    { "degree", 0x00b0 }, { "plusminus", 0x00b1 }, { "twosuperior", 0x00b2 },
    { "threesuperior", 0x00b3 }, { "acute", 0x00b4 }, { "mu", 0x00b5 },
    { "paragraph", 0x00b6 }, { "periodcentered", 0x00b7 },
    { "cedilla", 0x00b8 }, { "onesuperior", 0x00b9 },
    { "ordmasculine", 0x00ba }, { "guillemotright", 0x00bb },
    { "onequarter", 0x00bc }, { "onehalf", 0x00bd },
    { "threequarters", 0x00be }, { "questiondown", 0x00bf },
    { "Agrave", 0x00c0 }, { "Aacute", 0x00c1 }, { "Acircumflex", 0x00c2 },
    { "Atilde", 0x00c3 }, { "Adieresis", 0x00c4 }, { "Aring", 0x00c5 },
    { "AE", 0x00c6 }, { "Ccedilla", 0x00c7 }, { "Egrave", 0x00c8 },
    { "Eacute", 0x00c9 }, { "Ecircumflex", 0x00ca }, { "Edieresis", 0x00cb },
    { "Igrave", 0x00cc }, { "Iacute", 0x00cd }, { "Icircumflex", 0x00ce },
    { "Idieresis", 0x00cf }, { "Eth", 0x00d0 }, { "Ntilde", 0x00d1 },
    { "Ograve", 0x00d2 }, { "Oacute", 0x00d3 }, { "Ocircumflex", 0x00d4 },
    { "Otilde", 0x00d5 }, { "Odieresis", 0x00d6 }, { "multiply", 0x00d7 },
    { "Oslash", 0x00d8 }, { "Ugrave", 0x00d9 }, { "Uacute", 0x00da },
    { "Ucircumflex", 0x00db }, { "Udieresis", 0x00dc }, { "Yacute", 0x00dd },
    { "Thorn", 0x00de }, { "germandbls", 0x00df }, { "agrave", 0x00e0 },
    { "aacute", 0x00e1 }, { "acircumflex", 0x00e2 }, { "atilde", 0x00e3 },
    { "adieresis", 0x00e4 }, { "aring", 0x00e5 }, { "ae", 0x00e6 },
    { "ccedilla", 0x00e7 }, { "egrave", 0x00e8 }, { "eacute", 0x00e9 },
    { "ecircumflex", 0x00ea }, { "edieresis", 0x00eb }, { "igrave", 0x00ec },
    { "iacute", 0x00ed }, { "icircumflex", 0x00ee }, { "idieresis", 0x00ef },
    { "eth", 0x00f0 }, { "ntilde", 0x00f1 }, { "ograve", 0x00f2 },
    { "oacute", 0x00f3 }, { "ocircumflex", 0x00f4 }, { "otilde", 0x00f5 },
    { "odieresis", 0x00f6 }, { "divide", 0x00f7 }, { "oslash", 0x00f8 },
    { "ugrave", 0x00f9 }, { "uacute", 0x00fa }, { "ucircumflex", 0x00fb },
    { "udieresis", 0x00fc }, { "yacute", 0x00fd }, { "thorn", 0x00fe },
    { "ydieresis", 0x00ff },

    { "Alpha", 0x0391 }, { "Beta", 0x0392 }, { "Gamma", 0x0393 },
    { "Delta", 0x0394 }, { "Epsilon", 0x0395 }, { "Zeta", 0x0396 },
    { "Eta", 0x0397 }, { "Theta", 0x0398 }, { "Iota", 0x0399 },
    { "Kappa", 0x039a }, { "Lambda", 0x039b }, { "Mu", 0x039c },
    { "Nu", 0x039d }, { "Xi", 0x039e }, { "Omicron", 0x039f },
    { "Pi", 0x03a0 }, { "Rho", 0x03a1 }, { "Sigma", 0x03a3 },
    { "Tau", 0x03a4 }, { "Upsilon", 0x03a5 }, { "Phi", 0x03a6 },
    { "Chi", 0x03a7 }, { "Psi", 0x03a8 }, { "Omega", 0x03a9 },
    { "alpha", 0x03b1 }, { "beta", 0x03b2 }, { "gamma", 0x03b3 },
    { "delta", 0x03b4 }, { "epsilon", 0x03b5 }, { "zeta", 0x03b6 },
    { "eta", 0x03b7 }, { "theta", 0x03b8 }, { "iota", 0x03b9 },
    { "kappa", 0x03ba }, { "lambda", 0x03bb }, { "nu", 0x03bd },
    { "xi", 0x03be }, { "omicron", 0x03bf }, { "pi", 0x03c0 },
    { "rho", 0x03c1 }, { "sigma", 0x03c3 }, { "tau", 0x03c4 },
    { "upsilon", 0x03c5 }, { "phi", 0x03c6 }, { "chi", 0x03c7 },
    { "psi", 0x03c8 }, { "omega", 0x03c9 }, { "theta1", 0x03d1 },
    { "phi1", 0x03d5 }, { "omega1", 0x03d6 }, { "sigma1", 0x03c2 },

    { "universal", 0x2200 }, { "existential", 0x2203 },
    { "suchthat", 0x220b }, { "asteriskmath", 0x2217 },
    { "congruent", 0x2245 }, { "therefore", 0x2234 },
    { "perpendicular", 0x22a5 }, { "radicalex", 0xf8e5 },
    { "similar", 0x223c }, { "Upsilon1", 0x03d2 }, { "minute", 0x2032 },
    { "second", 0x2033 }, { "lessequal", 0x2264 }, { "greaterequal", 0x2265 },
    { "fraction", 0x2044 }, { "infinity", 0x221e }, { "club", 0x2663 },
    { "diamond", 0x2666 }, { "heart", 0x2665 }, { "spade", 0x2660 },
    { "arrowboth", 0x2194 }, { "arrowleft", 0x2190 }, { "arrowup", 0x2191 },
    { "arrowright", 0x2192 }, { "arrowdown", 0x2193 }, { "proportional", 0x221d },
    { "partialdiff", 0x2202 }, { "notequal", 0x2260 }, { "equivalence", 0x2261 },
    { "approxequal", 0x2248 }, { "arrowvertex", 0xf8e6 },
    { "arrowhorizex", 0xf8e7 }, { "carriagereturn", 0x21b5 },
    { "aleph", 0x2135 }, { "Ifraktur", 0x2111 }, { "Rfraktur", 0x211c },
    { "weierstrass", 0x2118 }, { "circlemultiply", 0x2297 },
    { "circleplus", 0x2295 }, { "emptyset", 0x2205 }, { "intersection", 0x2229 },
    { "union", 0x222a }, { "propersuperset", 0x2283 },
    { "reflexsuperset", 0x2287 }, { "notsubset", 0x2284 },
    { "propersubset", 0x2282 }, { "reflexsubset", 0x2286 },
    { "element", 0x2208 }, { "notelement", 0x2209 }, { "angle", 0x2220 },
    { "gradient", 0x2207 }, { "registerserif", 0xf6da },
    { "copyrightserif", 0xf6d9 }, { "trademarkserif", 0xf6db },
    { "product", 0x220f }, { "radical", 0x221a }, { "dotmath", 0x22c5 },
    { "logicaland", 0x2227 }, { "logicalor", 0x2228 },
    { "arrowdblboth", 0x21d4 }, { "arrowdblleft", 0x21d0 },
    { "arrowdblup", 0x21d1 }, { "arrowdblright", 0x21d2 },
    { "arrowdbldown", 0x21d3 }, { "lozenge", 0x25ca },
    { "angleleft", 0x2329 }, { "angleright", 0x232a },
    { "registersans", 0xf8e8 }, { "copyrightsans", 0xf8e9 },
    { "trademarksans", 0xf8ea }, { "summation", 0x2211 },
    { "integral", 0x222b }
};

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
    /* _INR(0, 2) | _OUTR(1, 2), written out to avoid a Norcroft warning. */
    const uint32_t regs = 0x60000007u;
    MyError err = _swix(Font_ReadEncodingFilename,
                        regs,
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
                            const char* candidate)
{
    return strlen(candidate) == length &&
           memcmp(name, candidate, length) == 0;
}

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
        if (glyphNameEquals(name, length, s_glyphUnicodeNames[i].name)) {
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
    if (length == 0 || glyphNameEquals(name, length, ".notdef"))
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
                if (glyphNameEquals(name, nameLength, "mu") && nextCharacter != 181)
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

SimpleEncoding simpleEncodingForIdentifier(const Font::Identifier& id)
{
    if (id.fieldEqualsAscii(Font::Identifier::Field_Encoding, "UTF8"))
        return SimpleEncoding_UTF8;

    return SimpleEncoding_None;
}

} // namespace AcornFont
