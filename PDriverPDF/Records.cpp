#include "Core/PDriver.h"
#include "Records.h"

#include <string.h>

namespace PDF {

ObjectRecord::ObjectRecord(ObjectId objectId) :
    m_objectId(objectId)
{
}

ImageRecord::ImageRecord(ObjectId objectId,
                         uint32_t width,
                         uint32_t height,
                         ImageColourSpace colourSpace,
                         const uint8_t* jpeg,
                         uint32_t length) :
    ObjectRecord(objectId),
    m_next(nullptr),
    m_width(width),
    m_height(height),
    m_length(length),
    m_colourSpace(colourSpace),
    m_initialJpeg(jpeg),
    m_data(nullptr)
{
}

ImageRecord::~ImageRecord()
{
    delete[] m_data;
}

bool ImageRecord::init()
{
    if (m_length == 0) {
        m_initialJpeg = nullptr;
        return true;
    }

    if (m_data != nullptr)
        return true;

    m_data = new uint8_t[m_length];
    if (m_data == nullptr)
        return false;

    memcpy(m_data, m_initialJpeg, m_length);
    m_initialJpeg = nullptr;
    return true;
}

FontRecord::FontRecord(ObjectId objectId,
                       uint32_t resourceId,
                       FontEncoding encoding,
                       const char* name) :
    ObjectRecord(objectId),
    m_next(nullptr),
    m_resourceId(resourceId),
    m_encoding(encoding),
    m_initialName(name),
    m_name(nullptr)
{
}

FontRecord::~FontRecord()
{
    delete[] m_name;
}

bool FontRecord::init()
{
    if (m_name != nullptr)
        return true;

    size_t nameLength = strlen(m_initialName);
    m_name = new char[nameLength + 1];
    if (m_name == nullptr)
        return false;

    memcpy(m_name, m_initialName, nameLength + 1);
    m_initialName = nullptr;
    return true;
}

} // namespace PDF
