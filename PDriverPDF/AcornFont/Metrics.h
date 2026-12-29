#ifndef PDRIVERPDF_ACORNFONT_METRICS_H
#define PDRIVERPDF_ACORNFONT_METRICS_H

#include "RLib/Geometry/Offset.h"

namespace AcornFont {

class Metrics
{
public:
    struct Header;
    struct KernPair
    {
        uint32_t m_key;
        int16_t  m_x;
        int16_t  m_y;
    };

    Metrics();
    ~Metrics();

    bool load(const char* path);
    void swap(Metrics& other);
    int32_t widthForCode(uint32_t sourceCode) const;
    int32_t heightForCode(uint32_t sourceCode) const;
    Geometry::Offset<int32_t> kernForPair(uint32_t left, uint32_t right) const;
    bool hasKerns() const { return m_kernCount != 0; }
    bool hasVerticalAdvances(bool kern) const
    {
        return m_heights != nullptr || (kern && m_verticalKerns);
    }

private:
    Metrics(const Metrics&);
    Metrics& operator=(const Metrics&);

    void clear();
    int32_t offsetForCode(uint32_t sourceCode, const int16_t* offsets,
                          int32_t defaultOffset) const;
    bool loadKerns(const uint8_t* table, uint32_t length, uint8_t flags);

    uint8_t*   m_map;
    int16_t*   m_widths;
    int16_t*   m_heights;
    int32_t    m_defaultWidth;
    uint32_t   m_mapSize;
    uint32_t   m_charCount;
    KernPair*  m_kerns;
    uint32_t   m_kernCount;
    bool       m_verticalKerns;

public: // norcroft namespace bug - can't define this outside
    struct Header
    {
        char     name[40];
        uint32_t xScale;
        uint32_t yScale;
        uint8_t  charCountLow;
        uint8_t  version;
        uint8_t  flags;
        uint8_t  charCountHigh;
    };
    ASSERT_RISCOS_WORDS(Header, 13);
    ASSERT_HOST_BYTES(Header, 52);
};

} // namespace AcornFont

#endif
