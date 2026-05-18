#ifndef PDRIVERPDF_ACORNFONT_RISCOSFONTLOADER_H
#define PDRIVERPDF_ACORNFONT_RISCOSFONTLOADER_H

#include "Metrics.h"
#include "Outlines.h"

#include "RLib/Font/FindTransform.h"
#include "RLib/Font/Identifier.h"

namespace AcornFont {

// Holds a raw Acorn/RISC OS font, which consists of multiple files so it's
// not obvious what to call it!
struct FontLoadResult
{
    FontLoadResult();

    Outlines            outlines;
    Metrics             metrics;
    bool                transformUsed;
    Font::FindTransform transform;
    char                resolvedDirectory[768];

private:
    FontLoadResult(const FontLoadResult&);
    FontLoadResult& operator=(const FontLoadResult&);
};

class FontLoader
{
public:
    bool load(FontLoadResult& result,
              FontHandle font,
              const Font::Identifier& identifier,
              uint32_t encoding);
    bool load(FontLoadResult& result,
              const char* directory,
              uint32_t encoding);

private:
    bool loadResolved(FontLoadResult& result,
                      const char* directory,
                      uint32_t encoding,
                      uint32_t depth);
    bool loadAliasedOutlines(FontLoadResult& result,
                             const char* directory,
                             const char* aliasPath,
                             const char* outlineLeaf,
                             uint32_t depth);
};

} // namespace AcornFont

#endif
