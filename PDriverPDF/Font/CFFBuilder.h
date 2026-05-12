#ifndef PDRIVERPDF_FONT_CFFBUILDER_H
#define PDRIVERPDF_FONT_CFFBUILDER_H

#include "RLibX/Utils/Vector.h"

namespace PDFFont {

class CIDSubset;
class Subset;

class CFFBuilder
{
public:
    bool buildType1C(const char* fontName, const Subset& subset);
    bool buildCIDType0C(const char* fontName, const CIDSubset& subset);
    bool buildSyntheticA(const char* fontName);

    const uint8_t* data() const { return m_bytes.data(); }
    uint32_t length() const { return m_bytes.size(); }

private:
    RLib::Vector<uint8_t> m_bytes;
};

} // namespace PDFFont

#endif
