#ifndef PDRIVERPDF_FONT_FONTFACE_H
#define PDRIVERPDF_FONT_FONTFACE_H

#include "Subset.h"

namespace AcornFont {

class FontFace
{
public:
    virtual ~FontFace() {}

    virtual bool addGlyphToSubset(uint32_t sourceCode,
                                  uint8_t subsetCode,
                                  const char* name,
                                  uint16_t sid,
                                  Subset& subset) const = 0;
};

} // namespace AcornFont

#endif
