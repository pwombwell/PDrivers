#pragma once

#include "RLibX/JPEG.h"

#include <stdint.h>

namespace PDF {

enum ImageColourSpace
{
    ImageColourSpace_Rgb,
    ImageColourSpace_Gray,
    ImageColourSpace_Indexed
};

enum ImageFilter
{
    ImageFilter_None,
    ImageFilter_DCT
};

enum FontEncoding
{
    FontEncoding_WinAnsi,
    FontEncoding_BuiltIn
};

class ObjectId
{
public:
    ObjectId() : m_value(0) {}
    ObjectId(uint32_t value) : m_value(value) {}

    uint32_t value() const { return m_value; }

private:
    uint32_t m_value;
};

class TypedObjectId
{
public:
    TypedObjectId() : m_objectId() {}

    ObjectId objectId() const { return m_objectId; }
    uint32_t value() const { return m_objectId.value(); }

protected:
    TypedObjectId(ObjectId objectId) : m_objectId(objectId) {}

private:
    ObjectId m_objectId;
};

class Document;
class Resources;
class Page;
class PageRef;
class ImageRegistry;
class FontRegistry;

class PagesRootObjectId : public TypedObjectId
{
public:
    PagesRootObjectId() {}

private:
    friend class Document;

    PagesRootObjectId(ObjectId objectId) : TypedObjectId(objectId) {}
};

class CatalogObjectId : public TypedObjectId
{
public:
    CatalogObjectId() {}

private:
    friend class Document;

    CatalogObjectId(ObjectId objectId) : TypedObjectId(objectId) {}
};

class ResourcesObjectId : public TypedObjectId
{
public:
    ResourcesObjectId() {}

private:
    friend class Resources;

    ResourcesObjectId(ObjectId objectId) : TypedObjectId(objectId) {}
};

class PageObjectId : public TypedObjectId
{
public:
    PageObjectId() {}

private:
    friend class PageRef;
    friend class Page;

    PageObjectId(ObjectId objectId) : TypedObjectId(objectId) {}
};

class ContentsObjectId : public TypedObjectId
{
public:
    ContentsObjectId() {}

private:
    friend class Page;

    ContentsObjectId(ObjectId objectId) : TypedObjectId(objectId) {}
};

class LengthObjectId : public TypedObjectId
{
public:
    LengthObjectId() {}

private:
    friend class Page;

    LengthObjectId(ObjectId objectId) : TypedObjectId(objectId) {}
};

class ObjectRecord
{
public:
    ObjectRecord(ObjectId objectId);

    ObjectId objectId() const { return m_objectId; }

private:
    ObjectId m_objectId;
};

class PageRef
{
public:
    PageRef() {}
    PageRef(PageObjectId objectId) : m_objectId(objectId) {}

    PageObjectId objectId() const { return m_objectId; }
    void setObjectId(PageObjectId objectId) { m_objectId = objectId; }

private:
    PageObjectId m_objectId;
};

class ImageRecord : public ObjectRecord
{
    friend class ImageRegistry;

public:
    ImageRecord(ObjectId objectId,
                const uint8_t* jpeg, uint32_t length,
                const JPEG::Info& info);
    ImageRecord(ObjectId objectId,
                uint32_t width, uint32_t height,
                ImageColourSpace colourSpace,
                uint32_t bitsPerComponent,
                const uint8_t* data, uint32_t length,
                const uint8_t* palette, uint32_t paletteLength,
                bool imageMask,
                ObjectId mask,
                ObjectId softMask);
    ~ImageRecord();

    bool init();

    ImageRecord* next() const { return m_next; }

    uint32_t width() const { return m_width; }
    uint32_t height() const { return m_height; }

    uint32_t dpiX() const { return m_info.dpiX(); }
    uint32_t dpiY() const { return m_info.dpiY(); }

    uint32_t length() const { return m_length; }

    ImageColourSpace colourSpace() const { return m_colourSpace; }
    ImageFilter filter() const { return m_filter; }
    uint32_t bitsPerComponent() const { return m_bitsPerComponent; }
    bool isImageMask() const { return m_imageMask; }
    ObjectId mask() const { return m_mask; }
    ObjectId softMask() const { return m_softMask; }

    const uint8_t* palette() const { return m_palette; }
    uint32_t paletteLength() const { return m_paletteLength; }
    uint32_t paletteEntries() const { return m_paletteLength / 3; }

    uint8_t* data() { return m_data; }
    const uint8_t* data() const { return m_data; }

private:
    const JPEG::Info m_info;
    ImageColourSpace m_colourSpace;
    ImageFilter m_filter;
    uint32_t m_width;
    uint32_t m_height;
    uint32_t m_bitsPerComponent;
    bool     m_imageMask;
    ObjectId m_mask;
    ObjectId m_softMask;

    const uint8_t*   m_initialJpeg;
    const uint8_t*   m_initialPalette;

    uint8_t*         m_data;
    uint32_t         m_length;
    uint8_t*         m_palette;
    uint32_t         m_paletteLength;

    ImageRecord*     m_next;
};

class FontRecord : public ObjectRecord
{
    friend class FontRegistry;

public:
    FontRecord(ObjectId objectId,
               uint32_t resourceId,
               FontEncoding encoding,
               const char* name);
    ~FontRecord();

    bool init();

    FontRecord* next() const { return m_next; }

    uint32_t resourceId() const { return m_resourceId; }

    FontEncoding encoding() const { return m_encoding; }
    bool usesWinAnsiEncoding() const { return m_encoding == FontEncoding_WinAnsi; }

    char* name() { return m_name; }
    const char* name() const { return m_name; }

private:
    FontRecord*  m_next;
    uint32_t     m_resourceId;
    FontEncoding m_encoding;
    const char*  m_initialName;
    char*        m_name;
};

} // namespace PDF
