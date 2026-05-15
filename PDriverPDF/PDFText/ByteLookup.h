#ifndef PDRIVERPDF_PDFTEXT_BYTELOOKUP_H
#define PDRIVERPDF_PDFTEXT_BYTELOOKUP_H

namespace PDFText {

// Fixed-size optional value table for byte-keyed mappings. This is mostly a
// typed replacement for the old parallel bool[256] and value[256] arrays.
template<class T>
class ByteLookup
{
public:
    ByteLookup() { clear(); }

    void clear()
    {
        for (uint32_t i = 0; i < 256; ++i) {
            m_available[i] = false;
            m_values[i] = T(0);
        }
    }

    void set(uint8_t key, T value)
    {
        m_available[key] = true;
        m_values[key] = value;
    }

    bool contains(uint8_t key) const
    {
        return m_available[key];
    }

    bool value(uint8_t key, T& out) const
    {
        if (!m_available[key])
            return false;

        out = m_values[key];
        return true;
    }

private:
    bool m_available[256];
    T    m_values[256];
};

} // namespace PDFText

#endif
