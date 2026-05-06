#ifndef PDRIVERPDF_PDFDOCUMENT_H
#define PDRIVERPDF_PDFDOCUMENT_H

#include <stdint.h>

#include "PDriverPDF/Records.h"
#include "RLibX/Utils/Vector.h"

class PDriverWS;

namespace PDF {

class ImageRegistry
{
public:
    ImageRegistry() : m_head(nullptr) {}
    ~ImageRegistry();

    void addHead(ImageRecord* image);

    ImageRecord* head() const { return m_head; }

private:
    ImageRecord* m_head;
};

class FontRegistry
{
public:
    FontRegistry();
    ~FontRegistry();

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
    ObjectTable();

    ObjectId newObject();

    bool setObjectOffset(ObjectId objectId, size_t offset);
    size_t objectOffset(ObjectId objectId) const { return m_offsets[objectId.value()]; }
    size_t objectCount() const { return m_nextObject - 1; }

private:
    uint32_t                m_nextObject;
    RLib::Vector<size_t>    m_offsets;
};

class Page
{
public:
    Page();

    void beginNewPage(ObjectTable& objectTable);

    PageObjectId pageObject() const { return m_pageObject; }
    ContentsObjectId contentsObject() const { return m_contentsObject; }
    LengthObjectId lengthObject() const { return m_lengthObject; }
    size_t streamLength() const { return m_streamLength; }

    void beginStream(size_t fileOffset);
    void closeStream(size_t fileOffset);
    void endStream();

    bool inPage() const { return m_inPage; }

private:
    PageObjectId     m_pageObject;
    ContentsObjectId m_contentsObject;
    LengthObjectId   m_lengthObject;
    size_t           m_streamStartOffset;
    size_t           m_streamLength;
    bool             m_inPage;
};

class Resources
{
public:
    Resources(ObjectTable& objectTable);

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
    Document();
    ~Document();

    MyError createNewPage();

    ObjectTable& objectTable() { return m_objectTable; }
    const ObjectTable& objectTable() const { return m_objectTable; }

    PagesRootObjectId pagesRootObject() const { return m_pagesRootObject; }
    CatalogObjectId catalogObject() const { return m_catalogObject; }

    Page& currentPage() { return m_currentPage; }
    const Page& currentPage() const { return m_currentPage; }

    uint32_t pageCount() const { return m_pageRefs.size(); }
    const PageRef& pageAt(uint32_t index) const { return m_pageRefs[index]; }

    ResourcesObjectId resourcesObject() const { return m_resources.resourcesObject(); }

    ImageRecord* firstImage() const { return m_resources.firstImage(); }
    FontRecord* firstFont() const { return m_resources.firstFont(); }

    ImageRecord* registerImage(const uint8_t* jpeg, uint32_t length,
                               const JPEG::Info& info);
    ImageRecord* registerImage(uint32_t width, uint32_t height,
                               ImageColourSpace colourSpace,
                               uint32_t bitsPerComponent,
                               const uint8_t* data, uint32_t length,
                               const uint8_t* palette = nullptr,
                               uint32_t paletteLength = 0,
                               bool imageMask = false,
                               ObjectId mask = ObjectId(),
                               ObjectId softMask = ObjectId());
    MyError registerFont(const char* fontName,
                         FontEncoding encoding,
                         PDriverWS& pdfWS,
                         FontRecord*& fontRecord);

private:
    ObjectId newObject() { return m_objectTable.newObject(); }

    ObjectTable       m_objectTable;
    PagesRootObjectId m_pagesRootObject;
    CatalogObjectId   m_catalogObject;
    RLib::Vector<PageRef> m_pageRefs;
    Page              m_currentPage;
    Resources         m_resources;
};

} // namespace PDF

#endif
