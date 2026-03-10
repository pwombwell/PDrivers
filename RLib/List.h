#pragma once

#include "Core/OS.h"

template <typename T>
class List {
public:
    void init() { m_head = nullptr; }
    T* head() const { return m_head; }

    void addHead(T* node)
    {
        if (node == nullptr)
            return;

        node->m_next = m_head;
        m_head = node;
    }

    void addTail(T* node)
    {
        if (node == nullptr)
            return;

        node->m_next = nullptr;

        if (m_head == nullptr) {
            m_head = node;
            return;
        }

        T* tail = m_head;
        while (tail->m_next != nullptr)
            tail = tail->m_next;

        tail->m_next = node;
    }

    _kernel_oserror* remove(T* target)
    {
        T** link = &m_head;
        T* node = m_head;
        while (node != nullptr) {
            if (node == target) {
                *link = node->m_next;
                return rma_free(node);
            }

            link = &node->m_next;
            node = node->m_next;
        }

        return nullptr;
    }

    _kernel_oserror* empty()
    {
        T* node = m_head;
        m_head = nullptr;

        while (node != nullptr) {
            T* next = node->m_next;
            _kernel_oserror* err = rma_free(node);
            if (err)
                return err;
            node = next;
        }

        return nullptr;
    }

    _kernel_oserror* copy(List<T>& newList) const
    {
        _kernel_oserror* err = newList.empty();
        if (err != nullptr)
            return err;

        const T* node = m_head;
        while (node != nullptr) {
            T* newNode = nullptr;
            err = node->copy(newNode);
            if (err != nullptr) {
                (void)newList.empty();
                return err;
            }

            newList.addHead(newNode);
            node = node->m_next;
        }

        return nullptr;
    }

private:
    T* m_head;
};
