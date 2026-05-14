#include "Identifier.h"

#include "FindTransform.h"

#include "RLib/RLib.h"

#include <string.h>

namespace riscos {
namespace Font {

static char identifierFieldLetter(Identifier::Field field)
{
    switch (field) {
    case Identifier::Field_FontName:
        return 'F';
    case Identifier::Field_Encoding:
        return 'E';
    case Identifier::Field_Matrix:
        return 'M';
    }

    return 0;
}

static const char* identifierSegmentEnd(const char* ptr, const char* end)
{
    while (ptr < end && uint8_t(*ptr) >= 32 && *ptr != '\\')
        ++ptr;

    return ptr;
}

static char identifierLowercaseAscii(char c)
{
    if (c >= 'A' && c <= 'Z')
        return c + ('a' - 'A');

    return c;
}

static char identifierSegmentChar(const Utils::StringView& view, size_t& pos)
{
    if (view.isNull() || pos >= view.length())
        return 0;

    char c = view.data()[pos++];
    if (c == '\\' || uint8_t(c) < 32)
        return 0;

    return identifierLowercaseAscii(c);
}

char Identifier::lowercaseAscii(char c)
{
    return identifierLowercaseAscii(c);
}

Utils::StringView Identifier::findField(Field field) const
{
    if (m_str.isNull())
        return Utils::StringView();

    const char letter = identifierFieldLetter(field);
    const char* ptr = m_str.data();
    const char* end = m_str.end();
    while (ptr < end) {
        char c = *ptr++;
        if (uint8_t(c) < 32)
            return Utils::StringView();

        if (c != '\\')
            continue;

        if (ptr >= end)
            return Utils::StringView();

        c = *ptr++;
        if (c == letter) {
            const char* fieldEnd = identifierSegmentEnd(ptr, end);
            return Utils::StringView(ptr, fieldEnd - ptr);
        }
    }

    return Utils::StringView();
}

Utils::StringView Identifier::locateName() const
{
    Utils::StringView name = findField(Field_FontName);
    if (!name.isNull())
        return name;

    if (m_str.empty())
        return Utils::StringView();

    const char* ptr = m_str.data();
    const char* end = identifierSegmentEnd(ptr, m_str.end());

    return Utils::StringView(ptr, end - ptr);
}

bool Identifier::fieldEqualsAscii(Field field, const char* text) const
{
    return compareSegmentCaseless(findField(field),
                                  Utils::StringView(text, strlen(text))) == 0;
}

int Identifier::compareByNameEncodingMatrix(const Font::Identifier& other) const
{
    const Utils::StringView name = locateName();
    const Utils::StringView otherName = other.locateName();
    if (name.empty() || otherName.empty())
        return -1;

    if (compareSegmentCaseless(name, otherName) != 0)
        return -1;

    if (compareSegmentCaseless(findField(Field_Encoding), other.findField(Field_Encoding)) != 0)
        return -1;

    if (compareSegmentCaseless(findField(Field_Matrix), other.findField(Field_Matrix)) != 0)
        return -1;

    return 0;
}

int Identifier::compareSegmentCaseless(const Utils::StringView& lhs,
                                       const Utils::StringView& rhs)
{
    if (lhs.isNull() && rhs.isNull())
        return 0;

    if (lhs.isNull() || rhs.isNull())
        return -1;

    size_t left = 0;
    size_t right = 0;
    for (;;) {
        char leftC = identifierSegmentChar(lhs, left);
        char rightC = identifierSegmentChar(rhs, right);
        if (leftC == 0 && rightC == 0)
            return 0;

        if (leftC != rightC)
            return -1;
    }
}

static bool readNumber(const char*& ptr, const char* end, int32_t& value)
{
    // We should have something in RLibX for parsing ints (that isn't a SWI).
    bool negative = false;
    if (ptr < end && (*ptr == '-' || *ptr == '+'))
        negative = *ptr++ == '-';

    if (ptr >= end || *ptr < '0' || *ptr > '9')
        return false;

    int32_t result = 0;
    while (ptr < end && *ptr >= '0' && *ptr <= '9')
        result = result * 10 + (*ptr++ - '0');

    value = negative ? -result : result;
    return true;
}

bool Identifier::parseMatrix(Font::FindTransform& matrix)
{
    Utils::StringView str(findField(Field_Matrix));

    if (str.empty())
        return false;

    const char* ptr = str.data();
    const char* end = str.end();

    int32_t* raw = matrix.rawWords();
    for (uint32_t i = 0; i < 6; ++i) {
        if (!readNumber(ptr, end, raw[i]))
            return false;

        // The docs say even the last entry must have a trailing space, but
        // I'll be generous.
        while (ptr < end && *ptr == ' ')
            ++ptr;
    }

    return true;
}

} } // namespace riscos::Font
