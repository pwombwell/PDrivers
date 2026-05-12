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
    m_initialCids(nullptr),
    m_initialCidWidths(nullptr),
    m_initialUnicodes(nullptr),
    m_fontFileData(nullptr),
    m_fontFileLength(0),
    m_firstChar(0),
    m_lastChar(0),
    m_bboxX0(0),
    m_bboxY0(0),
    m_bboxX1(0),
    m_bboxY1(0),
    m_cids(nullptr),
    m_cidWidths(nullptr),
    m_unicodes(nullptr),
    m_cidCount(0)
{
    for (uint32_t i = 0; i < 256; ++i) {
        m_widths[i] = 0;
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
    m_initialCids(nullptr),
    m_initialCidWidths(nullptr),
    m_initialUnicodes(nullptr),
    m_fontFileData(nullptr),
    m_fontFileLength(fontFileLength),
    m_firstChar(firstChar),
    m_lastChar(lastChar),
    m_bboxX0(bboxX0),
    m_bboxY0(bboxY0),
    m_bboxX1(bboxX1),
    m_bboxY1(bboxY1),
    m_cids(nullptr),
    m_cidWidths(nullptr),
    m_unicodes(nullptr),
    m_cidCount(0)
{
    for (uint32_t i = 0; i < 256; ++i) {
        m_widths[i] = widths[i];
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
    m_initialCids(cids),
    m_initialCidWidths(widths),
    m_initialUnicodes(unicodes),
    m_fontFileData(nullptr),
    m_fontFileLength(fontFileLength),
    m_firstChar(0),
    m_lastChar(0),
    m_bboxX0(bboxX0),
    m_bboxY0(bboxY0),
    m_bboxX1(bboxX1),
    m_bboxY1(bboxY1),
    m_cids(nullptr),
    m_cidWidths(nullptr),
    m_unicodes(nullptr),
    m_cidCount(cidCount)
{
    for (uint32_t i = 0; i < 256; ++i)
        m_widths[i] = 0;
}

FontRecord::~FontRecord()
{
    delete[] m_name;
    delete[] m_fontFileData;
    delete[] m_cids;
    delete[] m_cidWidths;
    delete[] m_unicodes;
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

    if (m_cidCount != 0 && m_cids == nullptr) {
        m_cids = new uint16_t[m_cidCount];
        m_cidWidths = new int32_t[m_cidCount];
        m_unicodes = new uint32_t[m_cidCount];
        if (m_cids == nullptr ||
            m_cidWidths == nullptr ||
            m_unicodes == nullptr)
            return false;

        for (uint32_t i = 0; i < m_cidCount; ++i) {
            m_cids[i] = m_initialCids[i];
            m_cidWidths[i] = m_initialCidWidths[i];
            m_unicodes[i] = m_initialUnicodes[i];
        }
        m_initialCids = nullptr;
        m_initialCidWidths = nullptr;
        m_initialUnicodes = nullptr;
    }

    return true;
}

} // namespace PDF
