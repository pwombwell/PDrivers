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

class FileU16
{
public:
    uint16_t get() const { return uint16_t(m_bytes[0] | (m_bytes[1] << 8)); }

private:
    uint8_t m_bytes[2];
};

class FileS16
{
public:
    int16_t get() const { return int16_t(uint16_t(m_bytes[0] | (m_bytes[1] << 8))); }

private:
    uint8_t m_bytes[2];
};

class FileU32
{
public:
    uint32_t get() const
    {
        return uint32_t(m_bytes[0]) |
               (uint32_t(m_bytes[1]) << 8) |
               (uint32_t(m_bytes[2]) << 16) |
               (uint32_t(m_bytes[3]) << 24);
    }

private:
    uint8_t m_bytes[4];
};

} // namespace AcornFont

#endif
