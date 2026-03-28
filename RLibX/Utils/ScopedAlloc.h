#ifndef RLIBX_UTILS_SCOPEDALLOC_H
#define RLIBX_UTILS_SCOPEDALLOC_H

#include "stddef.h"
#include "stdlib.h"

#include "RLib/RLib.h"

namespace riscos {

// Wrapper around malloc to free when it leaves scope.
// Only intended for simple POD types - does not construct/destruct entries.
template <typename T>
class ScopedAlloc
{
public:
    ScopedAlloc() : m_ptr(nullptr), m_bytes(0) {}

    ~ScopedAlloc() {
        free(m_ptr);
    }

//    ScopedMalloc(const ScopedMalloc&) = delete;
//    ScopedMalloc& operator=(const ScopedMalloc&) = delete;

//    ScopedMalloc(ScopedMalloc&& other)
//        : m_ptr(other.m_ptr), m_bytes(other.m_bytes)
//    {
//        other.m_ptr = nullptr;
//        other.m_bytes = 0;
//    }

//    ScopedMalloc& operator=(ScopedMalloc&& other)
//    {
//        if (this != &other) {
//            free(m_ptr);
//            m_ptr = other.m_ptr;
//            m_bytes = other.m_bytes;
//            other.m_ptr = nullptr;
//            other.m_bytes = 0;
//        }
//        return *this;
//    }

    MyError allocate(size_t count) {
        return allocateBytes(count * sizeof(T));
    }

    MyError allocateBytes(size_t bytes) {
        void* p = nullptr;
        if (bytes != 0)
            p = malloc(bytes);

        if (bytes != 0 && p == nullptr)
            return MyError::OOM();

        free(m_ptr);
        m_ptr = p;
        m_bytes = bytes;
        return nullptr;
    }

    void reset() {
        free(m_ptr);
        m_ptr = nullptr;
        m_bytes = 0;
    }

    T* get() const {
        return static_cast<T*>(m_ptr);
    }

    void* getVoid() const {
        return m_ptr;
    }

    T& operator[](size_t index) const {
        return get()[index];
    }

    T* release() {
        T* p = static_cast<T*>(m_ptr);
        m_ptr = nullptr;
        m_bytes = 0;
        return p;
    }

    size_t bytes() const {
        return m_bytes;
    }

    size_t count() const {
        return m_bytes / sizeof(T);
    }

    explicit operator bool() const {
        return m_ptr != nullptr;
    }

private:
    void*  m_ptr;
    size_t m_bytes;
};

} // namespace riscos

#endif
