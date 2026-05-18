#ifndef PDRIVERPDF_FONT_ENCODING_H
#define PDRIVERPDF_FONT_ENCODING_H

#include "RLib/RLib.h"
#include "RLib/Font/Identifier.h"
#include "RLibX/Utils/Vector.h"

namespace AcornFont {

enum SimpleEncoding
{
    SimpleEncoding_None,
    SimpleEncoding_UTF8
};

struct EncodingMapEntry
{
    uint32_t character;
    uint32_t unicode;
};

class EncodingMap
{
public:
    EncodingMap();

    void clear();
    bool load(FontHandle font,
              const Font::Identifier& identifier,
              const char* fontDirectory);

    bool unicodeForCharacter(uint32_t character, uint32_t& unicode) const;
    bool isUTF8() const { return m_utf8; }
    bool loaded() const { return m_loaded; }

private:
    bool loadFile(const char* path);
    bool set(uint32_t character, uint32_t unicode);

    bool                       m_utf8;
    bool                       m_loaded;
    RLib::Vector<EncodingMapEntry> m_entries;
};

SimpleEncoding simpleEncodingForIdentifier(const Font::Identifier& id);

} // namespace AcornFont

#endif
