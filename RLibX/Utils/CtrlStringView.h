#ifndef RLIBX_UTILS_CTRLSTRING_H
#define RLIBX_UTILS_CTRLSTRING_H

#include "RLibX/Utils/String.h"

#include <string.h>

namespace riscos {
namespace Utils {

// Wrapper for a control-terminated string.
class CtrlStringView
{
public:
    CtrlStringView() : m_str(nullptr), m_len(0) {}
    CtrlStringView(const char* str) : m_str(str) { m_len = calcLength(); }
    CtrlStringView(const char* str, size_t len) : m_str(str), m_len(len) {}

    const char* text() const { return m_str; } // Not necessarily null-terminated.
    size_t length() const { return m_len; }
    StringView view() const { return StringView(m_str, m_len); }

    bool isNull() const { return m_str == nullptr; }

    // Size includes terminator.
    size_t size() const { return m_str == nullptr ? 0 : length() + 1; }

    bool toString(Utils::String& out) const {
        return out.init(m_str, m_len);
    }

    bool equalsIgnoreCase(const CtrlStringView& rhs) const {
        return equalsIgnoreCase(rhs.m_str, rhs.m_len);
    }

    bool equalsIgnoreCase(const String& rhs) const {
        return equalsIgnoreCase(rhs.c_str(), rhs.length());
    }

private:
    bool equalsIgnoreCase(const char* rhsString, size_t rhsLength) const {
        size_t lhsPos = 0;
        size_t rhsPos = 0;

        for (;;) {
            char lhsCh = normalise(m_str, m_len, lhsPos);
            char rhsCh = normalise(rhsString, rhsLength, rhsPos);
            if (lhsCh != rhsCh)
                return false;

            if (lhsCh == '\0')
                return true;
        }
    }

    static char lowercaseAscii(char c) {
        if (c >= 'A' && c <= 'Z')
            return c + ('a' - 'A');

        return c;
    }

    static char normalise(const char* s, size_t len, size_t& pos) {
        if (s == nullptr)
            return '\0';

        if (pos >= len)
            return '\0';

        char c = lowercaseAscii(s[pos++]);
        if (uint8_t(c) < 32)
            return '\0';

        return c;
    }

    uint32_t calcLength() const {
        if (m_str == nullptr)
            return 0;

        uint32_t length = 0;
        while (uint8_t(m_str[length]) >= 32)
            length++;

        return length;
    }

private:
    const char* m_str;
    size_t      m_len;
};

} } // namespace riscos::Utils

#endif
