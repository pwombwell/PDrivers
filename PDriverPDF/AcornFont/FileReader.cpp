#include "Core/PDriver.h"

#include "FileReader.h"

#include "RLib/OS/File.h"
#include "RLibX/Utils/Debug.h"

namespace AcornFont {

FileReader::FileReader()
    : m_file(0)
    , m_length(0)
    , m_open(false)
{
}

FileReader::~FileReader()
{
    close();
}

bool FileReader::open(const char* path)
{
    close();

    FileHandle file = 0;
    if (riscos::OS::openFile(path, file) != nullptr) {
        debugLog("PDFDBG filereader open failed path=%s", path);
        return false;
    }

    if (file == 0) {
        debugLog("PDFDBG filereader open not found path=%s", path);
        return false;
    }

    debugLog("PDFDBG filereader open path=%s handle=%d",
             path,
             file);

    uint32_t length = 0;
    if (riscos::OS::args(riscos::OS::Args_ReadExt, file, 0, length) != nullptr) {
        debugLog("PDFDBG filereader args failed path=%s handle=%d",
                 path,
                 file);
        (void)riscos::OS::closeFile(file);
        return false;
    }

    m_file = file;
    m_length = length;
    m_open = true;
    return true;
}

void FileReader::close()
{
    if (m_open) {
        debugLog("PDFDBG filereader close handle=%d length=%u",
                 m_file,
                 m_length);
        (void)riscos::OS::closeFile(m_file);
        m_file = 0;
        m_open = false;
    }

    m_length = 0;
}

bool FileReader::read(void* data, uint32_t length)
{
    if (length == 0)
        return true;

    uint32_t unread = length;
    return m_open &&
           riscos::OS::readBlock(m_file, data, length, unread) == nullptr &&
           unread == 0;
}

bool FileReader::readAt(uint32_t offset, void* data, uint32_t length)
{
    if (length == 0)
        return true;

    if (offset > m_length || length > m_length - offset)
        return false;

    return seek(offset) && read(data, length);
}

bool FileReader::readAll(uint8_t*& data, uint32_t& length)
{
    data = nullptr;
    length = m_length;

    if (!m_open)
        return false;

    if (m_length == 0)
        return true;

    uint8_t* bytes = new uint8_t[m_length];
    if (bytes == nullptr)
        return false;

    if (!readAt(0, bytes, m_length)) {
        delete[] bytes;
        length = 0;
        return false;
    }

    data = bytes;
    return true;
}

bool FileReader::seek(uint32_t offset)
{
    if (!m_open || offset > m_length)
        return false;

    return riscos::OS::args(riscos::OS::Args_SetPtr, m_file, offset) == nullptr;
}

} // namespace AcornFont
