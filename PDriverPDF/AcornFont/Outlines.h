#ifndef PDRIVERPDF_ACORNFONT_OUTLINESFILE_H
#define PDRIVERPDF_ACORNFONT_OUTLINESFILE_H

#include "FileBuffer.h"

namespace AcornFont {


struct ChunkHeader
{
    FileU32 flags;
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
        FileU16  designSize;
        FileS16  x0;
        FileS16  y0;
        FileS16  width;
        FileS16  height;
    };

    struct HeaderV8
    {
        FileU32 chunkIndexOffset;
        FileU32 chunkCount;
        FileU32 scaffoldIndexCount;
        FileU32 scaffoldFlags;
        FileU32 reserved[5];
    };
};

} // namespace AcornFont

#endif
