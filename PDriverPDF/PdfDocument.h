#ifndef PDRIVERPDF_PDFDOCUMENT_H
#define PDRIVERPDF_PDFDOCUMENT_H

#include <stdint.h>

#include "PDriverPDF/Records.h"

class PDriverWS;
struct _kernel_oserror;

namespace PDF {

class ImageRegistry
{
public:
    void init();
    void freeDynamicStorage();
    void addHead(ImageRecord* image);

    ImageRecord* head() const { return m_head; }

private:
    ImageRecord* m_head;
};

class FontRegistry
{
public:
    void init();
    void freeDynamicStorage();
    void addHead(FontRecord* font);
    FontRecord* find(const char* fontName, FontEncoding encoding) const;
    uint32_t newResourceId();

    FontRecord* head() const { return m_head; }

private:
    FontRecord* m_head;
    uint32_t    m_nextResourceId;
};

class ObjectTable
{
public:
    void init();
    void freeDynamicStorage();
    ObjectId newObject();

    _kernel_oserror* ensureOffsetCapacity(ObjectId objectId);

    uint32_t fileOffset() const { return m_fileOffset; }
    void noteOutputByte() { m_fileOffset += 1; }

    void setObjectOffset(ObjectId objectId, uint32_t offset);
    uint32_t objectOffset(ObjectId objectId) const { return m_offsets[objectId.value()]; }
    uint32_t objectCount() const { return m_nextObject - 1; }

private:
    uint32_t  m_fileOffset;
    uint32_t  m_nextObject;
    uint32_t  m_offsetsCap;
    uint32_t  m_offsetsCount;
    uint32_t* m_offsets;
};

class Page
{
public:
    void init();
    void beginNewPage(ObjectTable& objectTable);

    PageObjectId pageObject() const { return m_pageObject; }
    ContentsObjectId contentsObject() const { return m_contentsObject; }
    LengthObjectId lengthObject() const { return m_lengthObject; }
    uint32_t streamLength() const { return m_streamLength; }

    void beginStream();
    void closeStream() { m_streamOpen = false; }
    void endStream();
    void noteOutputByte();

    bool inPage() const { return m_inPage; }

private:
    PageObjectId     m_pageObject;
    ContentsObjectId m_contentsObject;
    LengthObjectId   m_lengthObject;
    uint32_t         m_streamLength;
    bool             m_streamOpen;
    bool             m_inPage;
};

class Resources
{
public:
    void init(ObjectTable& objectTable);
    void freeDynamicStorage();

    ResourcesObjectId resourcesObject() const { return m_resourcesObject; }

    ImageRecord* firstImage() const { return m_images.head(); }
    FontRecord* firstFont() const { return m_fonts.head(); }

    void addImage(ImageRecord* image) { m_images.addHead(image); }
    void addFont(FontRecord* font) { m_fonts.addHead(font); }
    FontRecord* findFont(const char* fontName, FontEncoding encoding) const
    {
        return m_fonts.find(fontName, encoding);
    }
    uint32_t newFontResourceId() { return m_fonts.newResourceId(); }

private:
    ResourcesObjectId m_resourcesObject;
    FontRegistry      m_fonts;
    ImageRegistry     m_images;
};

class Document
{
public:
    void init();
    void freeDynamicStorage();
    void freeResourceStorage();
    void noteOutputByte();
    _kernel_oserror* createNewPage();

    ObjectTable& objectTable() { return m_objectTable; }
    const ObjectTable& objectTable() const { return m_objectTable; }

    PagesRootObjectId pagesRootObject() const { return m_pagesRootObject; }
    CatalogObjectId catalogObject() const { return m_catalogObject; }

    Page& currentPage() { return m_page; }
    const Page& currentPage() const { return m_page; }

    uint32_t pageCount() const { return m_pageRefsCount; }
    const PageRef& pageAt(uint32_t index) const { return m_pageRefs[index]; }

    ResourcesObjectId resourcesObject() const { return m_resources.resourcesObject(); }

    ImageRecord* firstImage() const { return m_resources.firstImage(); }
    FontRecord* firstFont() const { return m_resources.firstFont(); }

    _kernel_oserror* registerImage(const uint8_t* jpeg,
                                   uint32_t length,
                                   uint32_t width,
                                   uint32_t height,
                                   ImageColourSpace colourSpace,
                                   PDriverWS& pdfWS,
                                   ImageRecord*& imageRecord);
    _kernel_oserror* registerFont(const char* fontName,
                                  FontEncoding encoding,
                                  PDriverWS& pdfWS,
                                  FontRecord*& fontRecord);

private:
    _kernel_oserror* ensurePageRefCapacity();
    ObjectId newObject() { return m_objectTable.newObject(); }

    ObjectTable       m_objectTable;
    PagesRootObjectId m_pagesRootObject;
    CatalogObjectId   m_catalogObject;
    uint32_t          m_pageRefsCap;
    uint32_t          m_pageRefsCount;
    PageRef*          m_pageRefs;
    Page              m_page;
    Resources         m_resources;
};

} // namespace PDF

#endif
