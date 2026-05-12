#include "FontRecord.h"

#include "string.h"

namespace PDF {

FontRecord::FontRecord(ObjectId objectId,
                       uint32_t resourceId,
                       FontEncoding encoding,
                       const char* name) :
    ObjectRecord(objectId),
    m_next(nullptr),
    m_resourceId(resourceId),
    m_encoding(encoding),
    m_program(FontProgram_Base14),
    m_initialName(name),
    m_name(nullptr),
    m_descendantObjectId(),
    m_descriptorObjectId(),
    m_fontFileObjectId(),
    m_toUnicodeObjectId(),
    m_initialFontFileData(nullptr),
    m_fontFileData(nullptr),
    m_fontFileLength(0),
    m_firstChar(0),
    m_lastChar(0),
    m_bboxX0(0),
    m_bboxY0(0),
    m_bboxX1(0),
    m_bboxY1(0),
    m_cidCount(0)
{
    for (uint32_t i = 0; i < 256; ++i) {
        m_widths[i] = 0;
        m_cids[i] = 0;
        m_cidWidths[i] = 0;
        m_unicodes[i] = 0;
    }
}

FontRecord::FontRecord(ObjectId objectId,
                       uint32_t resourceId,
                       FontEncoding encoding,
                       const char* name,
                       ObjectId descriptorObjectId,
                       ObjectId fontFileObjectId,
                       const uint8_t* fontFileData,
                       uint32_t fontFileLength,
                       uint8_t firstChar,
                       uint8_t lastChar,
                       const int32_t* widths,
                       int32_t bboxX0,
                       int32_t bboxY0,
                       int32_t bboxX1,
                       int32_t bboxY1) :
    ObjectRecord(objectId),
    m_next(nullptr),
    m_resourceId(resourceId),
    m_encoding(encoding),
    m_program(FontProgram_Type1C),
    m_initialName(name),
    m_name(nullptr),
    m_descendantObjectId(),
    m_descriptorObjectId(descriptorObjectId),
    m_fontFileObjectId(fontFileObjectId),
    m_toUnicodeObjectId(),
    m_initialFontFileData(fontFileData),
    m_fontFileData(nullptr),
    m_fontFileLength(fontFileLength),
    m_firstChar(firstChar),
    m_lastChar(lastChar),
    m_bboxX0(bboxX0),
    m_bboxY0(bboxY0),
    m_bboxX1(bboxX1),
    m_bboxY1(bboxY1),
    m_cidCount(0)
{
    for (uint32_t i = 0; i < 256; ++i) {
        m_widths[i] = widths[i];
        m_cids[i] = 0;
        m_cidWidths[i] = 0;
        m_unicodes[i] = 0;
    }
}

FontRecord::FontRecord(ObjectId objectId,
                       uint32_t resourceId,
                       const char* name,
                       ObjectId descendantObjectId,
                       ObjectId descriptorObjectId,
                       ObjectId fontFileObjectId,
                       ObjectId toUnicodeObjectId,
                       const uint8_t* fontFileData,
                       uint32_t fontFileLength,
                       const uint16_t* cids,
                       const int32_t* widths,
                       const uint32_t* unicodes,
                       uint32_t cidCount,
                       int32_t bboxX0,
                       int32_t bboxY0,
                       int32_t bboxX1,
                       int32_t bboxY1) :
    ObjectRecord(objectId),
    m_next(nullptr),
    m_resourceId(resourceId),
    m_encoding(FontEncoding_BuiltIn),
    m_program(FontProgram_CIDType0C),
    m_initialName(name),
    m_name(nullptr),
    m_descendantObjectId(descendantObjectId),
    m_descriptorObjectId(descriptorObjectId),
    m_fontFileObjectId(fontFileObjectId),
    m_toUnicodeObjectId(toUnicodeObjectId),
    m_initialFontFileData(fontFileData),
    m_fontFileData(nullptr),
    m_fontFileLength(fontFileLength),
    m_firstChar(0),
    m_lastChar(0),
    m_bboxX0(bboxX0),
    m_bboxY0(bboxY0),
    m_bboxX1(bboxX1),
    m_bboxY1(bboxY1),
    m_cidCount(cidCount)
{
    for (uint32_t i = 0; i < 256; ++i) {
        m_widths[i] = 0;
        if (i < cidCount) {
            m_cids[i] = cids[i];
            m_cidWidths[i] = widths[i];
            m_unicodes[i] = unicodes[i];
        } else {
            m_cids[i] = 0;
            m_cidWidths[i] = 0;
            m_unicodes[i] = 0;
        }
    }
}

FontRecord::~FontRecord()
{
    delete[] m_name;
    delete[] m_fontFileData;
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

    if (m_fontFileLength != 0 && m_fontFileData == nullptr) {
        m_fontFileData = new uint8_t[m_fontFileLength];
        if (m_fontFileData == nullptr)
            return false;

        memcpy(m_fontFileData, m_initialFontFileData, m_fontFileLength);
        m_initialFontFileData = nullptr;
    }

    return true;
}

} // namespace PDF
