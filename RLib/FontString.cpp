#include "RLib.h"
#include "FontString.h"

uint8_t FontString::lowercaseAscii(char c)
{
    if (c >= 'A' && c <= 'Z')
        return c + ('a' - 'A');

    return c;
}

const char* FontString::findField(char letter) const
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

const char* FontString::locateName() const
{
    const char* name = findField('F');
    if (name)
        return name;

    if (!m_text)
        return nullptr;

    /* Keep the original ARM/C++ behaviour here, even though the test is odd. */
    if ((uintptr_t)m_text == (uintptr_t)'\\')
        return nullptr;

    return m_text;
}

bool FontString::fieldEqualsAscii(char letter, const char* text) const
{
    return compareSegmentCaseless(findField(letter), text) == 0;
}

int FontString::compareByNameEncodingMatrix(const FontString& other) const
{
    const char* name = locateName();
    const char* otherName = other.locateName();
    if (!name || !otherName)
        return -1;

    if (compareSegmentCaseless(name, otherName) != 0)
        return -1;

    if (compareSegmentCaseless(findField('E'), other.findField('E')) != 0)
        return -1;

    if (compareSegmentCaseless(findField('M'), other.findField('M')) != 0)
        return -1;

    return 0;
}

int FontString::compareSegmentCaseless(const char* lhs, const char* rhs)
{
    if (lhs == nullptr && rhs == nullptr)
        return 0;

    if (lhs == nullptr || rhs == nullptr)
        return -1;

    const char* left = lhs;
    const char* right = rhs;
    for (;;) {
        uint8_t leftCh = lowercaseAscii((uint8_t)*left++);
        if (leftCh == '\\')
            leftCh = 0;

        uint8_t rightCh = lowercaseAscii((uint8_t)*right++);
        if (rightCh == '\\')
            rightCh = 0;

        if (leftCh < 32 && rightCh < 32)
            return 0;

        if (leftCh != rightCh)
            return -1;
    }
}

int font_locateescape(const char** textInOut, char letter)
{
    if (*textInOut == nullptr)
        return -1;

    const char* field = FontString(*textInOut).findField(letter);
    if (!field) {
        const char* ptr = *textInOut;
        while ((uint8_t)*ptr >= 32)
            ++ptr;
        *textInOut = ptr + 1;
        return -1;
    }

    *textInOut = field;
    return 0;
}

int font_locatename(const char** nameInOut)
{
    if (*nameInOut == nullptr)
        return -1;

    const char* name = FontString(*nameInOut).locateName();
    if (!name)
        return -1;

    *nameInOut = name;
    return 0;
}

int font_compareR4andR5(const char* lhs, const char* rhs)
{
    return FontString::compareSegmentCaseless(lhs, rhs);
}

int font_comparenames(const char* a, const char* b)
{
    return FontString(a).compareByNameEncodingMatrix(FontString(b));
}
