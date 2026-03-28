#ifndef RLIBX_UTILS_SCOPEDALLOC_H
#define RLIBX_UTILS_SCOPEDALLOC_H

#include "stddef.h"
#include "stdlib.h"

#include "RLib/RLib.h"

namespace riscos {

template <typename T>
class ScopedArray
{
public:
    ScopedArray() : m_ptr(nullptr), m_count(0) {}

    ~ScopedArray() {
        delete[] m_ptr;
    }

    MyError allocate(size_t count) {
        delete[] m_ptr;
        m_ptr = nullptr;
        m_count = 0;

        if (count == 0)
            return nullptr;

        m_ptr = new T[count];
        if (m_ptr == nullptr)
            return MyError::OOM();

        m_count = count;
        return nullptr;
    }

    void reset() {
        delete[] m_ptr;
        m_ptr = nullptr;
        m_count = 0;
    }

    T* get() const {
        return m_ptr;
    }

    T& operator[](size_t index) const {
        return m_ptr[index];
    }

    T* release() {
        T* p = m_ptr;
        m_ptr = nullptr;
        m_count = 0;
        return p;
    }

    size_t count() const {
        return m_count;
    }

    explicit operator bool() const {
        return m_ptr != nullptr;
    }

private:
    ScopedArray(const ScopedArray&);
    ScopedArray& operator=(const ScopedArray&);

    T*     m_ptr;
    size_t m_count;
};

} // namespace riscos

#endif
