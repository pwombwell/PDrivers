#ifndef RLIBX_UTILS_DLIST_H
#define RLIBX_UTILS_DLIST_H

#include <cstddef>
#include <iterator>
#include <type_traits>

namespace RLibX {
namespace Utils {

/*
 * Intrusive doubly-linked list.
 *
 * Usage:
 *
 *   struct Job {
 *       int value;
 *       DListHook<Job> list_hook;
 *   };
 *
 *   DList<Job, &Job::list_hook> jobs;
 *   jobs.push_back(job);
 */

template <typename T>
class DListHook {
public:
    DListHook() : m_prev(nullptr) , m_next(nullptr) { }

    bool linked() const { return m_prev != nullptr; }

private:
    template <typename U, DListHook<U> U::* HookMember>
    friend class DList;

    DListHook* m_prev;
    DListHook* m_next;
};

template <typename T, DListHook<T> T::* HookMember>
class DList {
private:
    typedef DListHook<T> Hook;

    static Hook& hook(T& value) { return value.*HookMember; }
    static const Hook& hook(const T& value) { return value.*HookMember; }

    static std::ptrdiff_t hook_offset() {
        const T* ptr = nullptr;
        return reinterpret_cast<const char*>(&(ptr->*HookMember)) - reinterpret_cast<const char*>(ptr);
    }

    static T* value_from_hook(Hook* node) {
        if (!node || node == &sentinel_storage())
            return nullptr;

        return reinterpret_cast<T*>(reinterpret_cast<char*>(node) - hook_offset());
    }

    static const T* value_from_hook(const Hook* node) {
        if (!node || node == &sentinel_storage())
            return nullptr;

        return reinterpret_cast<const T*>(reinterpret_cast<const char*>(node) - hook_offset());
    }

    static Hook& sentinel_storage() {
        static Hook sentinel;
        return sentinel;
    }

    Hook m_root;
    std::size_t m_size;

    static void link_between(Hook* node, Hook* prev, Hook* next) {
        node->m_prev = prev;
        node->m_next = next;
        prev->m_next = node;
        next->m_prev = node;
    }

    static void unlink_node(Hook* node) {
        Hook* prev = node->m_prev;
        Hook* next = node->m_next;
        prev->m_next = next;
        next->m_prev = prev;
        node->m_prev = nullptr;
        node->m_next = nullptr;
    }

public:
    class iterator {
    public:
        typedef std::bidirectional_iterator_tag iterator_category;
        typedef T value_type;
        typedef std::ptrdiff_t difference_type;
        typedef T* pointer;
        typedef T& reference;

        iterator() : m_node(nullptr) { }
        explicit iterator(Hook* node) : m_node(node) { }

        reference operator*() const { return *value_from_hook(m_node); }
        pointer operator->() const { return value_from_hook(m_node); }

        iterator& operator++() {
            m_node = m_node->m_next;
            return *this;
        }

        iterator operator++(int) {
            iterator tmp(*this);
            ++(*this);
            return tmp;
        }

        iterator& operator--() {
            m_node = m_node->m_prev;
            return *this;
        }

        iterator operator--(int) {
            iterator tmp(*this);
            --(*this);
            return tmp;
        }

        bool operator==(const iterator& other) const {
            return m_node == other.m_node;
        }

        bool operator!=(const iterator& other) const {
            return m_node != other.m_node;
        }

    private:
        friend class DList;
        Hook* m_node;
    };

    class const_iterator {
    public:
        typedef std::bidirectional_iterator_tag iterator_category;
        typedef T value_type;
        typedef std::ptrdiff_t difference_type;
        typedef const T* pointer;
        typedef const T& reference;

        const_iterator() : m_node(nullptr) { }
        explicit const_iterator(const Hook* node) : m_node(node) { }
        const_iterator(const iterator& other) : m_node(other.m_node) { }

        reference operator*() const { return *value_from_hook(m_node); }
        pointer operator->() const { return value_from_hook(m_node); }

        const_iterator& operator++() {
            m_node = m_node->m_next;
            return *this;
        }

        const_iterator operator++(int) {
            const_iterator tmp(*this);
            ++(*this);
            return tmp;
        }

        const_iterator& operator--() {
            m_node = m_node->m_prev;
            return *this;
        }

        const_iterator operator--(int) {
            const_iterator tmp(*this);
            --(*this);
            return tmp;
        }

        bool operator==(const const_iterator& other) const {
            return m_node == other.m_node;
        }

        bool operator!=(const const_iterator& other) const {
            return m_node != other.m_node;
        }

    private:
        friend class DList;
        const Hook* m_node;
    };

    DList()
        : m_root()
        , m_size(0)
    {
        m_root.m_prev = &m_root;
        m_root.m_next = &m_root;
    }

    DList(const DList&) = delete;
    DList& operator=(const DList&) = delete;

    bool empty() const { return m_root.m_next == &m_root; }

    std::size_t size() const { return m_size; }

    iterator begin() { return iterator(m_root.m_next); }
    const_iterator begin() const { return const_iterator(m_root.m_next); }
    const_iterator cbegin() const { return const_iterator(m_root.m_next); }

    iterator end() { return iterator(&m_root); }
    const_iterator end() const { return const_iterator(&m_root); }
    const_iterator cend() const { return const_iterator(&m_root); }

    T& front() { return *value_from_hook(m_root.m_next); }
    const T& front() const { return *value_from_hook(m_root.m_next); }

    T& back() { return *value_from_hook(m_root.m_prev); }
    const T& back() const { return *value_from_hook(m_root.m_prev); }

    void push_front(T& value) {
        Hook& node = hook(value);
        if (node.linked())
            unlink(value);

        link_between(&node, &m_root, m_root.m_next);
        ++m_size;
    }

    void push_back(T& value) {
        Hook& node = hook(value);
        if (node.linked())
            unlink(value);

        link_between(&node, m_root.m_prev, &m_root);
        ++m_size;
    }

    iterator insert(iterator pos, T& value) {
        Hook& node = hook(value);
        if (node.linked())
            unlink(value);

        link_between(&node, pos.m_node->m_prev, pos.m_node);
        ++m_size;
        return iterator(&node);
    }

    void pop_front() {
        if (!empty())
            erase(begin());
    }

    void pop_back() {
        if (!empty()) {
            iterator it(end());
            --it;
            erase(it);
        }
    }

    iterator erase(iterator pos) {
        Hook* node = pos.m_node;
        iterator next(node->m_next);
        unlink_node(node);
        --m_size;
        return next;
    }

    void unlink(T& value) {
        Hook& node = hook(value);
        if (!node.linked())
            return;

        unlink_node(&node);
        --m_size;
    }

    void clear() {
        while (!empty())
            pop_front();
    }

    bool contains(const T& value) const { return hook(value).linked(); }
};

} // namespace Utils
} // namespace RLibX

#endif
