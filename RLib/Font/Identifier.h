#ifndef RLIB_FONT_IDENTIFIER_H
#define RLIB_FONT_IDENTIFIER_H

#include "RLibX/Utils/String.h"

namespace riscos {
namespace Font {
class FindTransform;

// Trivial parsing of escaped font identifier strings such as \F...\E...\M....
// Does not own the string - only use on the stack.
class Identifier
{
public:
    Identifier(const Utils::StringView& str) : m_str(str) {}
    Identifier(const Utils::String& str) : m_str(str.view()) {}

    const Utils::StringView& text() const { return m_str; }

    enum Field { Field_FontName, Field_Encoding, Field_Matrix };

    Utils::StringView findField(Field field) const;

    // Return any font name, even if not specified with '\F'.
    Utils::StringView locateName() const;

    bool fieldEqualsAscii(Field field, const char* text) const;

    int compareByNameEncodingMatrix(const Identifier& other) const;

    static int compareSegmentCaseless(const Utils::StringView& lhs,
                                      const Utils::StringView& rhs);

    bool parseMatrix(Font::FindTransform& matrix);

private:
    static char lowercaseAscii(char c);

    const Utils::StringView m_str;
};

} } // namespace riscos::Font

#endif
