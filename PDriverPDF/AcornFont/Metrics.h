#ifndef PDRIVERPDF_ACORNFONT_METRICS_H
#define PDRIVERPDF_ACORNFONT_METRICS_H

#include "FileBuffer.h"

namespace AcornFont {

class Metrics
{
public:
    struct Header;

    Metrics();

    bool load(FileBuffer& buffer);
    void swap(Metrics& other);
    int32_t widthForCode(uint32_t sourceCode) const;

private:
    Metrics(const Metrics&);
    Metrics& operator=(const Metrics&);

    FileBuffer m_buffer;
    uint32_t   m_mapOffset;
    uint32_t   m_mapSize;
    uint32_t   m_widthsOffset;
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
