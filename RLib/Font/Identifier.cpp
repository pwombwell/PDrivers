#include "kernel.h"

#include "Identifier.h"

#include "RLib/RLib.h"

namespace riscos {
namespace Font {

char Identifier::lowercaseAscii(char c)
{
    if (c >= 'A' && c <= 'Z')
        return c + ('a' - 'A');

    return c;
}

const char* Identifier::findField(char letter) const
{
    if (!m_text)
        return nullptr;

    const char* ptr = m_text;
    for (;;) {
        char c = *ptr++;
        if (uint8_t(c) < 32)
            return nullptr;

        if (c != '\\')
            continue;

        c = *ptr++;
        if (c == letter)
            return ptr;
    }
}

Utils::StringView Identifier::locateName() const
{
    Utils::StringView name = findField(Field_Name);
    if (!name.empty())
        return name;

    if (m_str.empty())
        return Utils::StringView();

//    // Keep the original ARM/C++ behaviour here, even though the test is odd.
//    if ((uintptr_t)m_text == (uintptr_t)'\\')
//        return nullptr;

    return m_str;
}

bool Identifier::fieldEqualsAscii(Field field, const char* text) const
{
    return compareSegmentCaseless(findField(field), text) == 0;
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

int Identifier::compareSegmentCaseless(const char* lhs, const char* rhs)
{
    if (lhs == 0 && rhs == 0)
        return 0;

    if (lhs == 0 || rhs == 0)
        return -1;

    const char* left = lhs;
    const char* right = rhs;
    for (;;) {
        char leftC = lowercaseAscii((uint8_t)*left++);
        if (leftC == '\\')
            leftC = 0;

        char rightC = lowercaseAscii((uint8_t)*right++);
        if (rightC == '\\')
            rightC = 0;

        if (leftC < 32 && rightC < 32)
            return 0;

        if (leftC != rightC)
            return -1;
    }
}

} } // namespace riscos::Font
