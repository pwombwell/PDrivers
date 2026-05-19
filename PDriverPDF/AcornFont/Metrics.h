#ifndef PDRIVERPDF_ACORNFONT_METRICS_H
#define PDRIVERPDF_ACORNFONT_METRICS_H

namespace AcornFont {

class Metrics
{
public:
    struct Header;

    Metrics();
    ~Metrics();

    bool load(const char* path);
    void swap(Metrics& other);
    int32_t widthForCode(uint32_t sourceCode) const;

private:
    Metrics(const Metrics&);
    Metrics& operator=(const Metrics&);

    void clear();

    uint8_t*   m_map;
    int16_t*   m_widths;
    int32_t    m_defaultWidth;
    uint32_t   m_mapSize;
    uint32_t   m_charCount;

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
