#include "Core/PDriver.h"
#include "Document.h"

#include "GlobalWS.h"

#include "Core/MsgCode.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <string.h>

namespace PDF {

ImageRegistry::~ImageRegistry()
{
    ImageRecord* image = m_head;
    m_head = nullptr;

    while (image != nullptr) {
        ImageRecord* next = image->next();
        delete image;
        image = next;
    }
}

void ImageRegistry::addHead(ImageRecord* image)
{
    image->m_next = m_head;
    m_head = image;
}

FontRegistry::FontRegistry()
{
    m_head = nullptr;
    m_nextResourceId = 1;
}

FontRegistry::~FontRegistry()
{
    FontRecord* font = m_head;
    m_head = nullptr;

    while (font != nullptr) {
        FontRecord* next = font->next();
        delete font;
        font = next;
    }
}

void FontRegistry::addHead(FontRecord* font)
{
    font->m_next = m_head;
    m_head = font;
}

FontRecord* FontRegistry::find(const char* fontName, FontEncoding encoding) const
{
    FontRecord* font = m_head;
    while (font != nullptr) {
        if (font->encoding() == encoding && strcmp(font->name(), fontName) == 0)
            return font;

        font = font->next();
    }

    return nullptr;
}

uint32_t FontRegistry::newResourceId()
{
    uint32_t resourceId = m_nextResourceId;
    m_nextResourceId += 1;
    return resourceId;
}

ObjectTable::ObjectTable()
    : m_nextObject(1)
    , m_offsetsCap(0)
    , m_offsetsCount(0)
    , m_offsets(nullptr)
{}

ObjectTable::~ObjectTable()
{
    if (m_offsets != nullptr) {
        (void)rma_free(m_offsets);
        m_offsets = nullptr;
        m_offsetsCap = 0;
        m_offsetsCount = 0;
    }
}

ObjectId ObjectTable::newObject()
{
    ObjectId objectId(m_nextObject);
    m_nextObject += 1;
    return objectId;
}

MyError ObjectTable::ensureOffsetCapacity(ObjectId objectId)
{
    uint32_t needed = objectId.value() + 1;
    if (m_offsetsCap >= needed)
        return nullptr;

    uint32_t newCap = (m_offsetsCap == 0) ? 64 : m_offsetsCap;
    while (newCap < needed)
        newCap *= 2;

    void* newBlock = nullptr;
    MyError err = rma_claim(newCap * sizeof(size_t), newBlock);
    if (err != nullptr)
        return err;

    memset(newBlock, 0, newCap * sizeof(size_t));
    if (m_offsets != nullptr) {
        memcpy(newBlock, m_offsets, m_offsetsCap * sizeof(size_t));
        (void)rma_free(m_offsets);
    }

    m_offsets = (size_t*)newBlock;
    m_offsetsCap = newCap;
    m_offsetsCount = needed;
    return nullptr;
}

void ObjectTable::setObjectOffset(ObjectId objectId, size_t offset)
{
    m_offsets[objectId.value()] = offset;
}

Page::Page()
    : m_streamStartOffset(0)
    , m_streamLength(0)
    , m_inPage(false)
{}

void Page::beginNewPage(ObjectTable& objectTable)
{
    m_pageObject = PageObjectId(objectTable.newObject());
    m_contentsObject = ContentsObjectId(objectTable.newObject());
    m_lengthObject = LengthObjectId(objectTable.newObject());
    m_streamStartOffset = 0;
    m_streamLength = 0;
    m_inPage = false;
}

void Page::beginStream(size_t fileOffset)
{
    m_streamStartOffset = fileOffset;
    m_streamLength = 0;
    m_inPage = true;
}

void Page::closeStream(size_t fileOffset)
{
    m_streamLength = fileOffset - m_streamStartOffset;
}

void Page::endStream()
{
    m_inPage = false;
}

Resources::Resources(ObjectTable& objectTable)
    : m_resourcesObject(ResourcesObjectId(objectTable.newObject()))
{}

// Document --------------------------------------------------------------------
Document::Document()
    : m_pagesRootObject(PagesRootObjectId(m_objectTable.newObject()))
    , m_catalogObject(CatalogObjectId(m_objectTable.newObject()))
    , m_pageRefsCap(0)
    , m_pageRefsCount(0)
    , m_pageRefs(nullptr)
    , m_resources(m_objectTable)
{}

Document::~Document()
{
    if (m_pageRefs != nullptr) {
        (void)rma_free(m_pageRefs);
        m_pageRefs = nullptr;
        m_pageRefsCap = 0;
        m_pageRefsCount = 0;
    }
}

MyError Document::ensurePageRefCapacity()
{
    if (m_pageRefsCount < m_pageRefsCap)
        return nullptr;

    uint32_t newCap = (m_pageRefsCap == 0) ? 64 : m_pageRefsCap * 2;

    void* newBlock = nullptr;
    MyError err = rma_claim(newCap * sizeof(PageRef), newBlock);
    if (err != nullptr)
        return err;

    if (m_pageRefs != nullptr) {
        memcpy(newBlock, m_pageRefs, m_pageRefsCap * sizeof(PageRef));
        (void)rma_free(m_pageRefs);
    }

    m_pageRefs = (PageRef*)newBlock;
    m_pageRefsCap = newCap;
    return nullptr;
}

MyError Document::createNewPage()
{
    MyError err = ensurePageRefCapacity();
    if (err != nullptr)
        return err;

    m_currentPage.beginNewPage(m_objectTable);
    m_pageRefs[m_pageRefsCount] = PageRef(m_currentPage.pageObject());
    m_pageRefsCount += 1;
    return nullptr;
}

ImageRecord* Document::registerImage(const uint8_t* jpeg, uint32_t length,
                                     const JPEG::Info& info)
{
    ImageRecord* imageRecord;

    imageRecord = new ImageRecord(newObject(), jpeg, length, info);
    if (!imageRecord || !imageRecord->init()) {
        delete imageRecord;
        return nullptr;
    }

    m_resources.addImage(imageRecord);
    return imageRecord;
}

MyError Document::registerFont(const char* fontName,
                                        FontEncoding encoding,
                                        PDriverWS& pdfWS,
                                        FontRecord*& fontRecord)
{
    fontRecord = m_resources.findFont(fontName, encoding);
    if (fontRecord != nullptr)
        return nullptr;

    fontRecord = new FontRecord(newObject(),
                                m_resources.newFontResourceId(),
                                encoding,
                                fontName);
    if (fontRecord == nullptr || !fontRecord->init()) {
        delete fontRecord;
        fontRecord = nullptr;
        return MyError::OOM();
    }

    m_resources.addFont(fontRecord);
    return nullptr;
}

} // namespace PDF
