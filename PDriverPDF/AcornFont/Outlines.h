#ifndef PDRIVERPDF_ACORNFONT_OUTLINESFILE_H
#define PDRIVERPDF_ACORNFONT_OUTLINESFILE_H

#include "FileBuffer.h"

namespace AcornFont {


struct ChunkHeader
{
    uint32_t flags;
};

class Outlines
{
public:
    Outlines();

    struct Header;
    struct HeaderV8;

    bool load(FileBuffer& buffer);
    void swap(Outlines& other);

    const uint8_t* data() const { return m_buffer.data(); }
    uint32_t length() const { return m_buffer.length(); }
    uint8_t version() const { return m_version; }
    int32_t designSize() const { return m_designSize; }
    uint32_t glyphChunkCount() const { return m_chunkCount; }

    const uint8_t* charData(uint32_t sourceCode, uint32_t& chunkEnd) const;

private:
    Outlines(const Outlines&);
    Outlines& operator=(const Outlines&);

    FileBuffer m_buffer;
    uint8_t    m_version;
    int32_t    m_designSize;
    uint32_t   m_chunkIndexOffset;
    uint32_t   m_chunkCount;

public: // norcroft namespace bug. bah.
    struct Header
    {
        char     tag[4];
        uint8_t  bitsPerPixel;
        uint8_t  version;
        uint16_t designSize;
        int16_t  x0;
        int16_t  y0;
        int16_t  width;
        int16_t  height;
    };
    ASSERT_RISCOS_WORDS(Header, 4);
    ASSERT_HOST_MATCHES_WORDS(Header, 4);

    struct HeaderV8
    {
        uint32_t chunkIndexOffset;
        uint32_t chunkCount;
        uint32_t scaffoldIndexCount;
        uint32_t scaffoldFlags;
        uint32_t reserved[5];
    };
    ASSERT_RISCOS_WORDS(HeaderV8, 9);
    ASSERT_HOST_MATCHES_WORDS(HeaderV8, 9);
};

} // namespace AcornFont

#endif
