#ifndef PDRIVERPDF_FONT_STRINGVIEW_H
#define PDRIVERPDF_FONT_STRINGVIEW_H

#include "RLib/RLib.h"

namespace PDFFont {

class StringView
{
public:
    StringView() : m_data(nullptr), m_length(0) { }
    StringView(const char* data, uint32_t length) : m_data(data), m_length(length) { }

    const char* data() const { return m_data; }
    const char* end() const { return m_data + m_length; }
    uint32_t length() const { return m_length; }
    bool empty() const { return m_length == 0; }

private:
    const char* m_data;
    uint32_t    m_length;
};

} // namespace PDFFont

#endif
