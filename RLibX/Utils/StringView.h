#ifndef RLIBX_UTILS_STRINGVIEW_H
#define RLIBX_UTILS_STRINGVIEW_H

#include "RLib/RLib.h"

namespace riscos {
namespace Utils {

class StringView
{
public:
    StringView() : m_data(nullptr), m_length(0) { }
    StringView(const char* data, size_t length) : m_data(data), m_length(length) { }

    const char* data() const { return m_data; }
    const char* text() const { return m_data; }
    const char* end() const { return m_data == nullptr ? nullptr : m_data + m_length; }
    size_t length() const { return m_length; }

    // Null or empty string.
    bool empty() const { return m_length == 0; }
    // Null string (no pointer).
    bool isNull() const { return m_data == nullptr; }

private:
    const char* m_data;
    size_t    m_length;
};

} } // namespace riscos::Utils

#endif
