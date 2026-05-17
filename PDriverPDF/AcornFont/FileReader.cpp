#include "Core/PDriver.h"

#include "FileReader.h"

#include <stdio.h>

namespace AcornFont {

FileReader::FileReader()
    : m_file(nullptr)
    , m_length(0)
{
}

FileReader::~FileReader()
{
    close();
}

bool FileReader::open(const char* path)
{
    close();

    FILE* file = fopen(path, "rb");
    if (file == nullptr)
        return false;

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return false;
    }

    long length = ftell(file);
    if (length < 0 || (unsigned long)length > 0xffffffffu) {
        fclose(file);
        return false;
    }

    if (fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return false;
    }

    m_file = file;
    m_length = (uint32_t)length;
    return true;
}

void FileReader::close()
{
    if (m_file != nullptr) {
        fclose(m_file);
        m_file = nullptr;
    }

    m_length = 0;
}

bool FileReader::read(void* data, uint32_t length)
{
    if (length == 0)
        return true;

    return m_file != nullptr &&
           fread(data, 1, length, m_file) == length;
}

bool FileReader::readAt(uint32_t offset, void* data, uint32_t length)
{
    if (length == 0)
        return true;

    if (offset > m_length || length > m_length - offset)
        return false;

    return seek(offset) && read(data, length);
}

bool FileReader::seek(uint32_t offset)
{
    if (m_file == nullptr || offset > m_length)
        return false;

    return fseek(m_file, (long)offset, SEEK_SET) == 0;
}

} // namespace AcornFont
