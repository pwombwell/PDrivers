#include "Core/PDriver.h"

#include "FileBuffer.h"

#include <stdio.h>
#include <string.h>

namespace AcornFont {

FileBuffer::~FileBuffer()
{
    delete[] m_data;
}

void FileBuffer::swap(FileBuffer& other)
{
    uint8_t* data = m_data;
    uint32_t length = m_length;

    m_data = other.m_data;
    m_length = other.m_length;

    other.m_data = data;
    other.m_length = length;
}

bool FileBuffer::load(const char* path)
{
    delete[] m_data;
    m_data = nullptr;
    m_length = 0;

#if 0
    // No point in reporting errors to the caller - they'll be too obscure.
    FileHandle file;
    if (!OS::openFile(path, file))
        return false;

    uint32_t extent;
    if (OS::getExtent(file, extent) && extent > 0) {
        m_data = new uint8_t[extent];

        if (m_data != nullptr) {
            uint32_t read;
            if (!OS::readBlock(file, m_data, extent, read)) {
                delete [] m_data;
                m_data = nullptr;

                return false;
            }

            m_length = extent;
        }
    }

    OS::closeFile(file);

    return true;

#else
    FILE* file = fopen(path, "rb");
    if (file == nullptr)
        return false;

    uint8_t* data = nullptr;
    long length = 0;
    bool ok = false;

    if (fseek(file, 0, SEEK_END) == 0) {
        length = ftell(file);

        if (length > 0 && fseek(file, 0, SEEK_SET) == 0) {
            data = new uint8_t[length];

            if (data && (fread(data, 1, length, file) == (size_t)length)) {
                m_data = data;
                m_length = uint32_t(length);
                ok = true;
            }
        }
    }

    fclose(file);

    return ok;
#endif
}



} // namespace AcornFont
