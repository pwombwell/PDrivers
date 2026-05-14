#include "String.h"

#include "CtrlStringView.h"

#include <stdlib.h>
#include <string.h>

namespace riscos {
namespace Utils {

struct StringStorage
{
    size_t  refCount;
    size_t  length;

    const char* text() const { return (const char*)(this + 1); }
    char* text() { return (char*)(this + 1); }
};

String::String(const String& rhs)
{
    retain(rhs.m_storage);
}

String::~String()
{
    release();
}

String& String::operator=(const String& rhs)
{
    release();
    retain(rhs.m_storage);
    return *this;
}

bool String::init(const char* s)
{
    if (s == nullptr) {
        clear();
        return true;
    }

    return init(s, strlen(s));
}

bool String::init(const char* s, size_t length)
{
    clear();

    if (s == nullptr)
        return true;

    if (!allocate(s, length))
        return false;

    return true;
}

bool String::init(const StringView& view)
{
    return init(view.data(), view.length());
}

bool String::init(const CtrlStringView& view)
{
    return init(view.text(), view.length());
}

void String::clear()
{
    release();
    m_storage = nullptr;
}

const char* String::text() const
{
    if (m_storage == nullptr)
        return nullptr;

    return m_storage->text();
}

size_t String::length() const
{
    if (m_storage == nullptr)
        return 0;

    return m_storage->length;
}

bool String::allocate(const char* text, size_t length)
{
    m_storage = (StringStorage*)malloc(sizeof(StringStorage) + length + 1);
    if (m_storage == nullptr)
        return false;

    m_storage->refCount = 1;
    m_storage->length = length;
    memcpy(m_storage->text(), text, length);
    m_storage->text()[length] = '\0';
    return true;
}

void String::retain(StringStorage* s)
{
    m_storage = s;
    if (s != nullptr)
        ++s->refCount;
}

void String::release()
{
    if (m_storage != nullptr && --m_storage->refCount == 0)
        free(m_storage);
}

bool String::compare(const String& rhs) const
{
    // The two m_storage members have been checked and don't match.
    if (m_storage == nullptr || rhs.m_storage == nullptr)
        return false;

    if (m_storage->length != rhs.m_storage->length)
        return false;

    return memcmp(m_storage->text(), rhs.m_storage->text(), m_storage->length) == 0;
}

} } // namespace riscos::Utils
