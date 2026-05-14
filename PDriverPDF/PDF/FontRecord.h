#pragma once

#include "FontRegistry.h"
#include "ObjectId.h"
#include "ObjectRecord.h"

#include "AcornFont/Subset.h"
#include "PDFFont/CIDSubset.h"

#include "RLibX/Utils/String.h"

#include <stdint.h>

struct JobWS;

namespace PDF {

class FontRecord : public ObjectRecord
{
    friend class FontRegistry;

public:
    virtual ~FontRecord();

    virtual bool init() { return true; }

    FontRecord* next() const { return m_next; }

    uint32_t resourceId() const { return m_resourceId; }

    FontEncoding encoding() const { return m_encoding; }
    bool usesWinAnsiEncoding() const { return m_encoding == FontEncoding_WinAnsi; }
    FontProgramme programme() const { return m_programme; }

    const Utils::String& name() const { return m_name; }

    virtual bool prepareEmbeddedData();
    virtual MyError writeObjects(JobWS& job) = 0;

protected:
    FontRecord(ObjectId objectId,
               uint32_t resourceId,
               FontEncoding encoding,
               FontProgramme programme,
               const Utils::String& name);

private:
    FontRecord(const FontRecord&);
    FontRecord& operator=(const FontRecord&);

    FontRecord*    m_next;
    uint32_t       m_resourceId;
    FontEncoding   m_encoding;
    FontProgramme  m_programme;
    Utils::String  m_name;
};

class Base14FontRecord : public FontRecord
{
public:
    Base14FontRecord(ObjectId objectId,
                     uint32_t resourceId,
                     FontEncoding encoding,
                     const Utils::String& name);

    virtual MyError writeObjects(JobWS& job);

private:
    Base14FontRecord(const Base14FontRecord&);
    Base14FontRecord& operator=(const Base14FontRecord&);
};

class Type1CFontRecord : public FontRecord
{
public:
    Type1CFontRecord(ObjectId objectId,
                     uint32_t resourceId,
                     FontEncoding encoding,
                     const Utils::String& name,
                     ObjectId descriptorObjectId,
                     ObjectId fontFileObjectId,
                     const uint8_t* fontFileData,
                     uint32_t fontFileLength,
                     uint8_t firstChar,
                     uint8_t lastChar,
                     const int32_t* widths,
                     const Geometry::Rect<int32_t>& bbox);

    Type1CFontRecord(ObjectId objectId,
                     uint32_t resourceId,
                     FontEncoding encoding,
                     const Utils::String& name,
                     ObjectId descriptorObjectId,
                     ObjectId fontFileObjectId);
    virtual ~Type1CFontRecord();

    virtual bool init();

    virtual bool prepareEmbeddedData();
    virtual MyError writeObjects(JobWS& job);

    bool emptyEmbeddedSubset() const;
    bool contains(uint8_t code) const;
    uint8_t firstChar() const { return m_firstChar; }
    uint8_t lastChar() const { return m_lastChar; }
    int32_t width(uint8_t c) const { return m_widths[c]; }
    AcornFont::Subset& subset() { return m_subset; }

private:
    Type1CFontRecord(const Type1CFontRecord&);
    Type1CFontRecord& operator=(const Type1CFontRecord&);

    ObjectId       m_descriptorObjectId;
    ObjectId       m_fontFileObjectId;
    const uint8_t* m_initialFontFileData;
    uint8_t*       m_fontFileData;
    uint32_t       m_fontFileLength;
    bool           m_dynamicEmbedded;
    uint8_t        m_firstChar;
    uint8_t        m_lastChar;
    int32_t        m_widths[256];

    Geometry::Rect<int32_t> m_bbox;
    AcornFont::Subset      m_subset;
};

class CIDType0CFontRecord : public FontRecord
{
public:
    CIDType0CFontRecord(ObjectId objectId,
                        uint32_t resourceId,
                        const Utils::String& name,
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
                        const Geometry::Rect<int32_t>& bbox);

    CIDType0CFontRecord(ObjectId objectId,
                        uint32_t resourceId,
                        const Utils::String& name,
                        ObjectId descendantObjectId,
                        ObjectId descriptorObjectId,
                        ObjectId fontFileObjectId,
                        ObjectId toUnicodeObjectId);
    virtual ~CIDType0CFontRecord();

    virtual bool init();

    virtual bool prepareEmbeddedData();
    virtual MyError writeObjects(JobWS& job);

    bool emptyEmbeddedSubset() const;
    bool contains(uint16_t cid) const;
    uint32_t cidCount() const { return m_cidCount; }
    uint16_t cidAt(uint32_t index) const { return m_cids[index]; }
    int32_t widthAt(uint32_t index) const { return m_widths[index]; }
    uint32_t unicodeAt(uint32_t index) const { return m_unicodes[index]; }
    PDFFont::CIDSubset& subset() { return m_subset; }

private:
    CIDType0CFontRecord(const CIDType0CFontRecord&);
    CIDType0CFontRecord& operator=(const CIDType0CFontRecord&);

    ObjectId        m_descendantObjectId;
    ObjectId        m_descriptorObjectId;
    ObjectId        m_fontFileObjectId;
    ObjectId        m_toUnicodeObjectId;
    const uint8_t*  m_initialFontFileData;
    const uint16_t* m_initialCids;
    const int32_t*  m_initialWidths;
    const uint32_t* m_initialUnicodes;
    uint8_t*        m_fontFileData;
    uint32_t        m_fontFileLength;
    bool            m_dynamicEmbedded;

    Geometry::Rect<int32_t> m_bbox;

    uint16_t* m_cids;
    int32_t*  m_widths;
    uint32_t* m_unicodes;
    uint32_t  m_cidCount;
    PDFFont::CIDSubset m_subset;
};

} // namespace PDF
