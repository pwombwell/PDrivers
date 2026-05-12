#pragma once

#include "FontRegistry.h"
#include "ObjectId.h"
#include "ObjectRecord.h"

#include "Font/CIDSubset.h"
#include "Font/Subset.h"

#include <stdint.h>

namespace PDF {

class FontRecord : public ObjectRecord
{
    friend class FontRegistry;

public:
    FontRecord(ObjectId objectId,
               uint32_t resourceId,
               FontEncoding encoding,
               const char* name);
    FontRecord(ObjectId objectId,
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
               int32_t bboxY1);
    FontRecord(ObjectId objectId,
               uint32_t resourceId,
               FontEncoding encoding,
               const char* name,
               ObjectId descriptorObjectId,
               ObjectId fontFileObjectId);
    FontRecord(ObjectId objectId,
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
               int32_t bboxY1);
    FontRecord(ObjectId objectId,
               uint32_t resourceId,
               const char* name,
               ObjectId descendantObjectId,
               ObjectId descriptorObjectId,
               ObjectId fontFileObjectId,
               ObjectId toUnicodeObjectId);
    ~FontRecord();

    bool init();
    bool prepareEmbeddedData();

    FontRecord* next() const { return m_next; }

    uint32_t resourceId() const { return m_resourceId; }

    FontEncoding encoding() const { return m_encoding; }
    bool usesWinAnsiEncoding() const { return m_encoding == FontEncoding_WinAnsi; }
    FontProgram program() const { return m_program; }
    bool isEmbeddedType1C() const { return m_program == FontProgram_Type1C; }
    bool isEmbeddedCIDType0C() const { return m_program == FontProgram_CIDType0C; }

    ObjectId descendantObjectId() const { return m_descendantObjectId; }
    ObjectId descriptorObjectId() const { return m_descriptorObjectId; }
    ObjectId fontFileObjectId() const { return m_fontFileObjectId; }
    ObjectId toUnicodeObjectId() const { return m_toUnicodeObjectId; }

    uint8_t firstChar() const { return m_firstChar; }
    uint8_t lastChar() const { return m_lastChar; }
    int32_t width(uint8_t c) const { return m_widths[c]; }
    int32_t bboxX0() const { return m_bboxX0; }
    int32_t bboxY0() const { return m_bboxY0; }
    int32_t bboxX1() const { return m_bboxX1; }
    int32_t bboxY1() const { return m_bboxY1; }

    uint32_t cidCount() const { return m_cidCount; }
    uint16_t cidAt(uint32_t index) const { return m_cids[index]; }
    int32_t cidWidthAt(uint32_t index) const { return m_cidWidths[index]; }
    uint32_t unicodeAt(uint32_t index) const { return m_unicodes[index]; }

    const uint8_t* fontFileData() const { return m_fontFileData; }
    uint32_t fontFileLength() const { return m_fontFileLength; }
    bool emptyEmbeddedSubset() const;
    bool type1CContains(uint8_t code) const;
    bool cidContains(uint16_t cid) const;
    PDFFont::Subset& type1CSubset() { return m_type1CSubset; }
    PDFFont::CIDSubset& cidSubset() { return m_cidSubset; }

    char* name() { return m_name; }
    const char* name() const { return m_name; }

private:
    FontRecord(const FontRecord&);
    FontRecord& operator=(const FontRecord&);

    FontRecord*   m_next;
    uint32_t      m_resourceId;
    FontEncoding  m_encoding;
    FontProgram   m_program;
    const char*   m_initialName;
    char*         m_name;

    ObjectId      m_descendantObjectId;
    ObjectId      m_descriptorObjectId;
    ObjectId      m_fontFileObjectId;
    ObjectId      m_toUnicodeObjectId;
    const uint8_t* m_initialFontFileData;
    const uint16_t* m_initialCids;
    const int32_t* m_initialCidWidths;
    const uint32_t* m_initialUnicodes;
    uint8_t*      m_fontFileData;
    uint32_t      m_fontFileLength;
    bool          m_dynamicEmbedded;
    uint8_t       m_firstChar;
    uint8_t       m_lastChar;
    int32_t       m_widths[256];
    int32_t       m_bboxX0;
    int32_t       m_bboxY0;
    int32_t       m_bboxX1;
    int32_t       m_bboxY1;
    uint16_t*     m_cids;
    int32_t*      m_cidWidths;
    uint32_t*     m_unicodes;
    uint32_t      m_cidCount;
    PDFFont::Subset    m_type1CSubset;
    PDFFont::CIDSubset m_cidSubset;
};

} // namespace PDF
