#ifndef RLIBX_UTILS_STRING_H
#define RLIBX_UTILS_STRING_H

#include "StringView.h"

#include "RLib/RLib.h"

namespace riscos {
namespace Utils {

class CtrlStringView;

struct StringStorage;

// A simple ref-counted string.
class String
{
public:
    String() : m_storage(nullptr) { }
    String(const String& rhs);
    ~String();

    String& operator=(const String& rhs);

    bool operator==(const String& rhs) const;

    bool init(const char* s);
    bool init(const char* s, size_t length);
    bool init(const StringView& view);
    bool init(const CtrlStringView& view);

    void clear();

    /// Returns true if null - no storage allocated.
    bool isNull() const { return m_storage == nullptr; }

    /// Returns true if length is zero (may also be null).
    bool empty() const { return length() == 0; }

    const char* text() const;
    // Can return nullptr, "", or a null-terminated string.
    const char* c_str() const { return text(); }
    const char* data() const { return text(); }
    size_t length() const;
    StringView view() const { return StringView(data(), length()); }

private:
    bool allocate(const char* text, size_t length);
    void retain(StringStorage* s);
    void release();

    bool compare(const String& rhs) const;

private:
    StringStorage* m_storage;
};

inline bool String::operator==(const String& rhs) const {
    if (m_storage == rhs.m_storage)
        return true;

    return compare(rhs);
}


} } // namespace riscos::Utils

#endif
