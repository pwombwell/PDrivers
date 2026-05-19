#ifndef PDRIVERPDF_ACORNFONT_FILEREADER_H
#define PDRIVERPDF_ACORNFONT_FILEREADER_H

#include "RLib/RLib.h"

namespace AcornFont {

class FileReader
{
public:
    FileReader();
    ~FileReader();

    bool open(const char* path);
    void close();

    bool read(void* data, uint32_t length);
    bool readAt(uint32_t offset, void* data, uint32_t length);
    bool readAll(uint8_t*& data, uint32_t& length);
    bool seek(uint32_t offset);

    uint32_t length() const { return m_length; }

private:
    FileReader(const FileReader&);
    FileReader& operator=(const FileReader&);

    FileHandle m_file;
    uint32_t m_length;
    bool     m_open;
};

} // namespace AcornFont

#endif
