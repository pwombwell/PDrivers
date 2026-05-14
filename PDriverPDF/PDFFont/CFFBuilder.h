#ifndef PDRIVERPDF_FONT_CFFBUILDER_H
#define PDRIVERPDF_FONT_CFFBUILDER_H

#include "RLibX/Utils/Vector.h"

namespace riscos { namespace Utils {
class String;
} }

namespace AcornFont {
class Subset;
}

namespace PDFFont {

class CIDSubset;

class CFFBuilder
{
public:
    bool buildType1C(const Utils::String& fontName, const AcornFont::Subset& subset);
    bool buildCIDType0C(const Utils::String& fontName, const CIDSubset& subset);
    bool buildSyntheticA(const Utils::String& fontName);

    const uint8_t* data() const { return m_bytes.data(); }
    uint32_t length() const { return m_bytes.size(); }

private:
    RLib::Vector<uint8_t> m_bytes;
};

} // namespace PDFFont

#endif
