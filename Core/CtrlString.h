#ifndef CORE_CTRLSTRING_H
#define CORE_CTRLSTRING_H

#include "OS.h"

#include <stdlib.h>

// Wrapper for a control-terminated string.
class CtrlString
{
public:
    CtrlString() : m_text(nullptr) {}
    CtrlString(const char* text) : m_text(text) {}

    const char* text() const { return m_text; }
    bool isNull() const { return m_text == nullptr; }

    uint32_t length() const {
        if (m_text == nullptr)
            return 0;

        uint32_t length = 0;
        while (uint8_t(m_text[length]) >= 32)
            length++;

        return length;
    }

    // Size includes terminator.
    uint32_t size() const {
        return m_text == nullptr ? 0 : length() + 1;
    }

    void copyAsNul(char* dst) const
    {
        if (m_text == nullptr)
            return;

        const char* src = m_text;
        for (;;) {
            char c = *src++;
            if (uint8_t(c) < 32) {
                *dst = '\0';
                return;
            }

            *dst++ = c;
        }
    }

    const char* strdup() const
    {
        if (m_text == nullptr)
            return nullptr;

        char* text = (char*)malloc(size());
        if (text == nullptr)
            return nullptr;

        copyAsNul(text);
        return text;
    }

    bool equalsIgnoreCase(const CtrlString& other) const
    {
        const char* lhs = m_text;
        const char* rhs = other.m_text;

        for (;;) {
            char lhsCh = normalise(lhs);
            char rhsCh = normalise(rhs);
            if (lhsCh != rhsCh)
                return false;

            if (lhsCh == 0)
                return true;
        }
    }

private:
    static char lowercaseAscii(char ch) {
        if (ch >= 'A' && ch <= 'Z')
            return ch + ('a' - 'A');

        return ch;
    }

    static char normalise(const char*& text) {
        if (text == nullptr)
            return '\0';

        char c = lowercaseAscii(*text++);
        if (uint8_t(c) < 32)
            return '\0';

        return c;
    }

private:
    const char* m_text;
};

#endif
