#ifndef PDRIVERPDF_PDF_FONTREGISTRY_H
#define PDRIVERPDF_PDF_FONTREGISTRY_H

#include <stdint.h>

namespace riscos { namespace Utils {
class String;
}}

using namespace riscos;

namespace PDF {

enum FontEncoding
{
    FontEncoding_WinAnsi,
    FontEncoding_BuiltIn
};

enum FontProgramme
{
    FontProgramme_Base14,
    FontProgramme_Type1C,
    FontProgramme_CIDType0C
};

class FontRecord;

class FontRegistry
{
public:
    FontRegistry();
    ~FontRegistry();

    void addHead(FontRecord* font);
    FontRecord* find(const Utils::String& fontName,
                     FontEncoding encoding,
                     FontProgramme programme) const;
    uint32_t newResourceId();

    FontRecord* head() const { return m_head; }

private:
    FontRecord* m_head;
    uint32_t    m_nextResourceId;
};

} // namespace PDF

#endif
