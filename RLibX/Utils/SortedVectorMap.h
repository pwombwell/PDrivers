#ifndef RLIBX_UTILS_SORTEDVECTORMAP_H
#define RLIBX_UTILS_SORTEDVECTORMAP_H

#include "Vector.h"

namespace RLib {

template<class Key, class Value>
struct SortedVectorMapEntry
{
    Key   key;
    Value value;
};

template<class Key, class Value>
class SortedVectorMap
{
public:
    void clear();
    bool set(Key key, Value value);
    bool find(Key key, Value& value) const;

private:
    bool lowerBound(Key key, uint32_t& index) const;

    Vector<SortedVectorMapEntry<Key, Value> > m_entries;
};

template<class Key, class Value>
void SortedVectorMap<Key, Value>::clear()
{
    m_entries.clear();
}

template<class Key, class Value>
bool SortedVectorMap<Key, Value>::set(Key key, Value value)
{
    uint32_t index = 0;
    if (lowerBound(key, index)) {
        m_entries[index].value = value;
        return true;
    }

    SortedVectorMapEntry<Key, Value> entry;
    entry.key = key;
    entry.value = value;
    if (!m_entries.append(entry))
        return false;

    uint32_t pos = m_entries.size() - 1;
    while (pos > index) {
        SortedVectorMapEntry<Key, Value> tmp = m_entries[pos - 1];
        m_entries[pos - 1] = m_entries[pos];
        m_entries[pos] = tmp;
        --pos;
    }

    return true;
}

template<class Key, class Value>
bool SortedVectorMap<Key, Value>::find(Key key, Value& value) const
{
    uint32_t index = 0;
    if (!lowerBound(key, index))
        return false;

    value = m_entries[index].value;
    return true;
}

template<class Key, class Value>
bool SortedVectorMap<Key, Value>::lowerBound(Key key, uint32_t& index) const
{
    uint32_t first = 0;
    uint32_t count = m_entries.size();

    while (count != 0) {
        uint32_t step = count / 2;
        uint32_t mid = first + step;
        if (m_entries[mid].key < key) {
            first = mid + 1;
            count -= step + 1;
        } else {
            count = step;
        }
    }

    index = first;
    return index < m_entries.size() && m_entries[index].key == key;
}

} // namespace RLib

#endif
