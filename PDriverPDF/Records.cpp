#include "Core/PDriver.h"
#include "Records.h"

#include <string.h>

PdfObjectRecord::PdfObjectRecord(PdfObjectId objectId) :
    m_objectId(objectId)
{
}

PdfImageRecord::PdfImageRecord(PdfObjectId objectId,
                               uint32_t width,
                               uint32_t height,
                               PdfImageColourSpace colourSpace,
                               const uint8_t* jpeg,
                               uint32_t length) :
    PdfObjectRecord(objectId),
    m_next(nullptr),
    m_width(width),
    m_height(height),
    m_length(length),
    m_colourSpace(colourSpace),
    m_initialJpeg(jpeg),
    m_data(nullptr)
{
}

PdfImageRecord::~PdfImageRecord()
{
    delete[] m_data;
}

bool PdfImageRecord::init()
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

PdfFontRecord::PdfFontRecord(PdfObjectId objectId,
                             uint32_t resourceId,
                             PdfFontEncoding encoding,
                             const char* name) :
    PdfObjectRecord(objectId),
    m_next(nullptr),
    m_resourceId(resourceId),
    m_encoding(encoding),
    m_initialName(name),
    m_name(nullptr)
{
}

PdfFontRecord::~PdfFontRecord()
{
    delete[] m_name;
}

bool PdfFontRecord::init()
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
