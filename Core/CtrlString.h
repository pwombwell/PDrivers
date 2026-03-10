#ifndef CORE_CTRLSTRING_H
#define CORE_CTRLSTRING_H

#include "OS.h"

class CtrlString
{
public:
    CtrlString() : m_text(nullptr) {}
    CtrlString(const char* text) : m_text(text) {}

    const char* text() const { return m_text; }
    bool isNull() const { return m_text == nullptr; }

    uint32_t length() const
    {
        if (m_text == nullptr)
            return 0;

        uint32_t length = 0;
        while (uint8_t(m_text[length]) >= 32)
            length += 1;

        return length;
    }

    uint32_t size() const
    {
        if (m_text == nullptr)
            return 0;

        return length() + 1;
    }

    void copyAsNul(char* dst) const
    {
        if (m_text == nullptr)
            return;

        const char* src = m_text;
        for (;;) {
            char ch = *src++;
            if (uint8_t(ch) < 32) {
                *dst = '\0';
                return;
            }

            *dst++ = ch;
        }
    }

    _kernel_oserror* strdup(const char*& dst) const
    {
        if (m_text == nullptr) {
            dst = nullptr;
            return nullptr;
        }

        void* block = nullptr;
        _kernel_oserror* err = rma_claim(size(), block);
        if (err != nullptr)
            return err;

        char* text = (char*)block;
        copyAsNul(text);
        dst = text;
        return nullptr;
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
    static char lowercaseAscii(char ch)
    {
        if (ch >= 'A' && ch <= 'Z')
            return ch + ('a' - 'A');

        return ch;
    }

    static char normalise(const char*& text)
    {
        if (text == nullptr)
            return 0;

        char ch = lowercaseAscii(*text++);
        if (uint8_t(ch) < 32)
            return 0;

        return ch;
    }

    const char* m_text;
};

#endif
