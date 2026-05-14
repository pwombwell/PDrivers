#ifndef PDRIVERPDF_ACORNFONT_FILEBUFFER_H
#define PDRIVERPDF_ACORNFONT_FILEBUFFER_H

namespace AcornFont {

class FileBuffer
{
public:
    FileBuffer() : m_data(nullptr), m_length(0) {}
    ~FileBuffer();

    bool load(const char* path);
    void swap(FileBuffer& other);

    const uint8_t* data() const { return m_data; }
    uint32_t length() const { return m_length; }
    bool empty() const { return m_data == nullptr || m_length == 0; }

private:
    FileBuffer(const FileBuffer&);
    FileBuffer& operator=(const FileBuffer&);

    uint8_t* m_data;
    uint32_t m_length;
};

#if defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__)
#if __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error Acorn font files are read using native little-endian fields.
#endif
#endif

} // namespace AcornFont

#endif
