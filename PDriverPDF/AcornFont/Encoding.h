#ifndef PDRIVERPDF_FONT_ENCODING_H
#define PDRIVERPDF_FONT_ENCODING_H

#include "RLib/RLib.h"
#include "RLib/Font/Identifier.h"

namespace AcornFont {

enum SimpleEncoding
{
    SimpleEncoding_None,
    SimpleEncoding_AcornLatin1WinAnsi,
    SimpleEncoding_AcornLatin2WinAnsi,
    SimpleEncoding_AcornLatin3WinAnsi,
    SimpleEncoding_AcornLatin4WinAnsi,
    SimpleEncoding_AcornLatin5WinAnsi,
    SimpleEncoding_AcornLatin6WinAnsi,
    SimpleEncoding_AcornLatin7WinAnsi,
    SimpleEncoding_AcornLatin8WinAnsi,
    SimpleEncoding_AcornLatin9WinAnsi,
    SimpleEncoding_AcornLatin10WinAnsi,
    SimpleEncoding_UTF8
};

SimpleEncoding simpleEncodingForIdentifier(const Font::Identifier& id);

bool mapAcornLatinToWinAnsi(SimpleEncoding encoding, uint8_t in, uint8_t& out);
bool mapAcornLatinToUnicode(SimpleEncoding encoding, uint8_t in, uint32_t& out);
bool mapUnicodeToWinAnsi(uint32_t unicode, uint8_t& out);

MyError makeSimpleString(SimpleEncoding encoding,
                         const uint8_t* bytes,
                         uint32_t length,
                         const uint8_t*& mappedBytes,
                         uint8_t*& mappedAlloc,
                         bool& mappable);

} // namespace AcornFont

#endif
