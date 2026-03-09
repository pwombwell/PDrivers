#pragma once

#include <stdint.h>

enum PdfImageColourSpace
{
    PdfImageColourSpace_Rgb,
    PdfImageColourSpace_Gray
};

enum PdfFontEncoding
{
    PdfFontEncoding_WinAnsi,
    PdfFontEncoding_BuiltIn
};

class PdfObjectId
{
public:
    PdfObjectId() : m_value(0) {}
    PdfObjectId(uint32_t value) : m_value(value) {}

    uint32_t value() const { return m_value; }

private:
    uint32_t m_value;
};

class PdfTypedObjectId
{
public:
    PdfTypedObjectId() : m_objectId() {}

    PdfObjectId objectId() const { return m_objectId; }
    uint32_t value() const { return m_objectId.value(); }

protected:
    PdfTypedObjectId(PdfObjectId objectId) : m_objectId(objectId) {}

private:
    PdfObjectId m_objectId;
};

class PdfPagesRootObjectId : public PdfTypedObjectId
{
public:
    PdfPagesRootObjectId() {}

private:
    friend class PdfDocument;

    PdfPagesRootObjectId(PdfObjectId objectId) : PdfTypedObjectId(objectId) {}
};

class PdfCatalogObjectId : public PdfTypedObjectId
{
public:
    PdfCatalogObjectId() {}

private:
    friend class PdfDocument;

    PdfCatalogObjectId(PdfObjectId objectId) : PdfTypedObjectId(objectId) {}
};

class PdfResourcesObjectId : public PdfTypedObjectId
{
public:
    PdfResourcesObjectId() {}

private:
    friend class PdfResources;

    PdfResourcesObjectId(PdfObjectId objectId) : PdfTypedObjectId(objectId) {}
};

class PdfPageObjectId : public PdfTypedObjectId
{
public:
    PdfPageObjectId() {}

private:
    friend class PdfPageRef;
    friend class PdfPage;

    PdfPageObjectId(PdfObjectId objectId) : PdfTypedObjectId(objectId) {}
};

class PdfContentsObjectId : public PdfTypedObjectId
{
public:
    PdfContentsObjectId() {}

private:
    friend class PdfPage;

    PdfContentsObjectId(PdfObjectId objectId) : PdfTypedObjectId(objectId) {}
};

class PdfLengthObjectId : public PdfTypedObjectId
{
public:
    PdfLengthObjectId() {}

private:
    friend class PdfPage;

    PdfLengthObjectId(PdfObjectId objectId) : PdfTypedObjectId(objectId) {}
};

class PdfImageRegistry;
class PdfFontRegistry;

class PdfObjectRecord
{
public:
    PdfObjectRecord(PdfObjectId objectId);

    PdfObjectId objectId() const { return m_objectId; }

private:
    PdfObjectId m_objectId;
};

class PdfPageRef
{
public:
    PdfPageRef() {}
    PdfPageRef(PdfPageObjectId objectId) : m_objectId(objectId) {}

    PdfPageObjectId objectId() const { return m_objectId; }
    void setObjectId(PdfPageObjectId objectId) { m_objectId = objectId; }

private:
    PdfPageObjectId m_objectId;
};

class PdfImageRecord : public PdfObjectRecord
{
    friend class PdfImageRegistry;

public:
    PdfImageRecord(PdfObjectId objectId,
                   uint32_t width,
                   uint32_t height,
                   PdfImageColourSpace colourSpace,
                   const uint8_t* jpeg,
                   uint32_t length);
    ~PdfImageRecord();

    bool init();

    PdfImageRecord* next() const { return m_next; }

    uint32_t width() const { return m_width; }
    uint32_t height() const { return m_height; }
    uint32_t length() const { return m_length; }

    PdfImageColourSpace colourSpace() const { return m_colourSpace; }

    uint8_t* data() { return m_data; }
    const uint8_t* data() const { return m_data; }

private:
    PdfImageRecord*     m_next;
    uint32_t            m_width;
    uint32_t            m_height;
    uint32_t            m_length;
    PdfImageColourSpace m_colourSpace;
    const uint8_t*      m_initialJpeg;
    uint8_t*            m_data;
};

class PdfFontRecord : public PdfObjectRecord
{
    friend class PdfFontRegistry;

public:
    PdfFontRecord(PdfObjectId objectId,
                  uint32_t resourceId,
                  PdfFontEncoding encoding,
                  const char* name);
    ~PdfFontRecord();

    bool init();

    PdfFontRecord* next() const { return m_next; }

    uint32_t resourceId() const { return m_resourceId; }

    PdfFontEncoding encoding() const { return m_encoding; }
    bool usesWinAnsiEncoding() const { return m_encoding == PdfFontEncoding_WinAnsi; }

    char* name() { return m_name; }
    const char* name() const { return m_name; }

private:
    PdfFontRecord*  m_next;
    uint32_t        m_resourceId;
    PdfFontEncoding m_encoding;
    const char*     m_initialName;
    char*           m_name;
};
