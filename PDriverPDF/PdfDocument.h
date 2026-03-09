#ifndef PDRIVERPDF_PDFDOCUMENT_H
#define PDRIVERPDF_PDFDOCUMENT_H

#include <stdint.h>

#include "PDriverPDF/Records.h"

class PDriverWS;
struct _kernel_oserror;

class PdfImageRegistry
{
public:
    void init();
    void freeDynamicStorage();
    void addHead(PdfImageRecord* image);

    PdfImageRecord* head() const { return m_head; }

private:
    PdfImageRecord* m_head;
};

class PdfFontRegistry
{
public:
    void init();
    void freeDynamicStorage();
    void addHead(PdfFontRecord* font);
    PdfFontRecord* find(const char* fontName, PdfFontEncoding encoding) const;
    uint32_t newResourceId();

    PdfFontRecord* head() const { return m_head; }

private:
    PdfFontRecord* m_head;
    uint32_t       m_nextResourceId;
};

class PdfObjectTable
{
public:
    void init();
    void freeDynamicStorage();
    PdfObjectId newObject();

    _kernel_oserror* ensureOffsetCapacity(PdfObjectId objectId);

    uint32_t fileOffset() const { return m_fileOffset; }
    void noteOutputByte() { m_fileOffset += 1; }

    void setObjectOffset(PdfObjectId objectId, uint32_t offset);
    uint32_t objectOffset(PdfObjectId objectId) const { return m_offsets[objectId.value()]; }
    uint32_t objectCount() const { return m_nextObject - 1; }

private:
    uint32_t  m_fileOffset;
    uint32_t  m_nextObject;
    uint32_t  m_offsetsCap;
    uint32_t  m_offsetsCount;
    uint32_t* m_offsets;
};

class PdfPage
{
public:
    void init();
    void beginNewPage(PdfObjectTable& objectTable);

    PdfPageObjectId pageObject() const { return m_pageObject; }
    PdfContentsObjectId contentsObject() const { return m_contentsObject; }
    PdfLengthObjectId lengthObject() const { return m_lengthObject; }
    uint32_t streamLength() const { return m_streamLength; }

    void beginStream();
    void closeStream() { m_streamOpen = 0; }
    void endStream();
    void noteOutputByte();

    bool inPage() const { return m_inPage != 0; }

private:
    PdfPageObjectId     m_pageObject;
    PdfContentsObjectId m_contentsObject;
    PdfLengthObjectId   m_lengthObject;
    uint32_t            m_streamLength;
    uint8_t  m_streamOpen;
    uint8_t  m_inContent;
    uint8_t  m_inPage;
    uint8_t  m_padFlags;
};

class PdfResources
{
public:
    void init(PdfObjectTable& objectTable);
    void freeDynamicStorage();

    PdfResourcesObjectId resourcesObject() const { return m_resourcesObject; }

    PdfImageRecord* firstImage() const { return m_images.head(); }
    PdfFontRecord* firstFont() const { return m_fonts.head(); }

    void addImage(PdfImageRecord* image) { m_images.addHead(image); }
    void addFont(PdfFontRecord* font) { m_fonts.addHead(font); }
    PdfFontRecord* findFont(const char* fontName, PdfFontEncoding encoding) const
    {
        return m_fonts.find(fontName, encoding);
    }
    uint32_t newFontResourceId() { return m_fonts.newResourceId(); }

private:
    PdfResourcesObjectId m_resourcesObject;
    PdfFontRegistry  m_fonts;
    PdfImageRegistry m_images;
};

class PdfDocument
{
public:
    void init();
    void freeDynamicStorage();
    void freeResourceStorage();
    void noteOutputByte();
    _kernel_oserror* createNewPage();

    PdfObjectTable& objectTable() { return m_objectTable; }
    const PdfObjectTable& objectTable() const { return m_objectTable; }

    PdfPagesRootObjectId pagesRootObject() const { return m_pagesRootObject; }
    PdfCatalogObjectId catalogObject() const { return m_catalogObject; }

    PdfPage& currentPage() { return m_page; }
    const PdfPage& currentPage() const { return m_page; }

    uint32_t pageCount() const { return m_pageRefsCount; }
    const PdfPageRef& pageAt(uint32_t index) const { return m_pageRefs[index]; }

    PdfResourcesObjectId resourcesObject() const { return m_resources.resourcesObject(); }

    PdfImageRecord* firstImage() const { return m_resources.firstImage(); }
    PdfFontRecord* firstFont() const { return m_resources.firstFont(); }

    _kernel_oserror* registerImage(const uint8_t* jpeg,
                                   uint32_t length,
                                   uint32_t width,
                                   uint32_t height,
                                   PdfImageColourSpace colourSpace,
                                   PDriverWS& pdfWS,
                                   PdfImageRecord*& imageRecord);
    _kernel_oserror* registerFont(const char* fontName,
                                  PdfFontEncoding encoding,
                                  PDriverWS& pdfWS,
                                  PdfFontRecord*& fontRecord);

private:
    _kernel_oserror* ensurePageRefCapacity();
    PdfObjectId newObject() { return m_objectTable.newObject(); }

    PdfObjectTable     m_objectTable;
    PdfPagesRootObjectId m_pagesRootObject;
    PdfCatalogObjectId m_catalogObject;
    uint32_t         m_pageRefsCap;
    uint32_t         m_pageRefsCount;
    PdfPageRef*      m_pageRefs;
    PdfPage          m_page;
    PdfResources     m_resources;
};

#endif
