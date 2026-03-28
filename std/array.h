#ifndef NORCROFT_STD_ARRAY_H
#define NORCROFT_STD_ARRAY_H

#include <cstddef.h>

namespace std {

template<class T, std::size_t N>
struct array {
    typedef T value_type;
    typedef value_type* pointer;
    typedef const value_type* const_pointer;
    typedef value_type& reference;
    typedef const value_type& const_reference;
    typedef value_type* iterator;
    typedef const value_type* const_iterator;
    typedef std::size_t size_type;

    value_type _elems[N ? N : 1];

    reference operator[](size_type i) { return _elems[i]; }
    const_reference operator[](size_type i) const { return _elems[i]; }

    reference front() { return _elems[0]; }
    const_reference front() const { return _elems[0]; }

    reference back() { return _elems[N - 1]; }
    const_reference back() const { return _elems[N - 1]; }

    pointer data() { return _elems; }
    const_pointer data() const { return _elems; }

    iterator begin() { return _elems; }
    const_iterator begin() const { return _elems; }
    const_iterator cbegin() const { return _elems; }

    iterator end() { return _elems + N; }
    const_iterator end() const { return _elems + N; }
    const_iterator cend() const { return _elems + N; }

    bool empty() const { return N == 0; }
    size_type size() const { return N; }
    size_type max_size() const { return N; }

    void fill(const value_type& value)
    {
        for (size_type i = 0; i < N; ++i)
            _elems[i] = value;
    }

    void swap(array& other)
    {
        for (size_type i = 0; i < N; ++i) {
            value_type tmp = _elems[i];
            _elems[i] = other._elems[i];
            other._elems[i] = tmp;
        }
    }
};

template<class T>
struct array<T, 0> {
    typedef T value_type;
    typedef value_type* pointer;
    typedef const value_type* const_pointer;
    typedef value_type& reference;
    typedef const value_type& const_reference;
    typedef value_type* iterator;
    typedef const value_type* const_iterator;
    typedef std::size_t size_type;

    pointer data() { return 0; }
    const_pointer data() const { return 0; }

    iterator begin() { return 0; }
    const_iterator begin() const { return 0; }
    const_iterator cbegin() const { return 0; }

    iterator end() { return 0; }
    const_iterator end() const { return 0; }
    const_iterator cend() const { return 0; }

    bool empty() const { return true; }
    size_type size() const { return 0; }
    size_type max_size() const { return 0; }

    void fill(const value_type&) {}
    void swap(array&) {}
};

template<class T, std::size_t N>
inline bool operator==(const array<T, N>& a, const array<T, N>& b)
{
    for (std::size_t i = 0; i < N; ++i) {
        if (!(a[i] == b[i]))
            return false;
    }
    return true;
}

template<class T, std::size_t N>
inline bool operator!=(const array<T, N>& a, const array<T, N>& b)
{
    return !(a == b);
}

template<class T, std::size_t N>
inline bool operator<(const array<T, N>& a, const array<T, N>& b)
{
    for (std::size_t i = 0; i < N; ++i) {
        if (a[i] < b[i])
            return true;
        if (b[i] < a[i])
            return false;
    }
    return false;
}

template<class T, std::size_t N>
inline bool operator>(const array<T, N>& a, const array<T, N>& b)
{
    return b < a;
}

template<class T, std::size_t N>
inline bool operator<=(const array<T, N>& a, const array<T, N>& b)
{
    return !(b < a);
}

template<class T, std::size_t N>
inline bool operator>=(const array<T, N>& a, const array<T, N>& b)
{
    return !(a < b);
}

template<class T, std::size_t N>
inline void swap(array<T, N>& a, array<T, N>& b)
{
    a.swap(b);
}

} // namespace std

#endif
