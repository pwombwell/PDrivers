#include "Core/PDriver.h"
#include "PdfDocument.h"

#include "GlobalWS.h"

#include "Core/MsgCode.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <string.h>

static inline CoreWS& wsFromPdf(PDriverWS& pdfWS)
{
    return (CoreWS&)pdfWS;
}

static _kernel_oserror* pdfHeapFail(PDriverWS& pdfWS)
{
    return LookupSingle(wsFromPdf(pdfWS), ErrorBlock_HeapFail_Alloc);
}

namespace PDF {

void ImageRegistry::init()
{
    m_head = nullptr;
}

void ImageRegistry::freeDynamicStorage()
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

void FontRegistry::init()
{
    m_head = nullptr;
    m_nextResourceId = 1;
}

void FontRegistry::freeDynamicStorage()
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

void ObjectTable::init()
{
    m_fileOffset = 0;
    m_nextObject = 1;
    m_offsetsCap = 0;
    m_offsetsCount = 0;
    m_offsets = nullptr;
}

void ObjectTable::freeDynamicStorage()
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

_kernel_oserror* ObjectTable::ensureOffsetCapacity(ObjectId objectId)
{
    uint32_t needed = objectId.value() + 1;
    if (m_offsetsCap >= needed)
        return nullptr;

    uint32_t newCap = (m_offsetsCap == 0) ? 64 : m_offsetsCap;
    while (newCap < needed)
        newCap *= 2;

    void* newBlock = nullptr;
    _kernel_oserror* err = rma_claim(newCap * sizeof(uint32_t), newBlock);
    if (err != nullptr)
        return err;

    memset(newBlock, 0, newCap * sizeof(uint32_t));
    if (m_offsets != nullptr) {
        memcpy(newBlock, m_offsets, m_offsetsCap * sizeof(uint32_t));
        (void)rma_free(m_offsets);
    }

    m_offsets = (uint32_t*)newBlock;
    m_offsetsCap = newCap;
    m_offsetsCount = needed;
    return nullptr;
}

void ObjectTable::setObjectOffset(ObjectId objectId, uint32_t offset)
{
    m_offsets[objectId.value()] = offset;
}

void Page::init()
{
    m_pageObject = PageObjectId();
    m_contentsObject = ContentsObjectId();
    m_lengthObject = LengthObjectId();
    m_streamLength = 0;
    m_streamOpen = false;
    m_inPage = false;
}

void Page::beginNewPage(ObjectTable& objectTable)
{
    init();
    m_pageObject = PageObjectId(objectTable.newObject());
    m_contentsObject = ContentsObjectId(objectTable.newObject());
    m_lengthObject = LengthObjectId(objectTable.newObject());
}

void Page::beginStream()
{
    m_streamLength = 0;
    m_streamOpen = true;
    m_inPage = true;
}

void Page::endStream()
{
    m_streamOpen = false;
    m_inPage = false;
}

void Page::noteOutputByte()
{
    if (m_streamOpen)
        m_streamLength += 1;
}

void Resources::init(ObjectTable& objectTable)
{
    m_resourcesObject = ResourcesObjectId(objectTable.newObject());
    m_fonts.init();
    m_images.init();
}

void Resources::freeDynamicStorage()
{
    m_fonts.freeDynamicStorage();
    m_images.freeDynamicStorage();
}

void Document::init()
{
    m_objectTable.init();
    m_pagesRootObject = PagesRootObjectId(m_objectTable.newObject());
    m_catalogObject = CatalogObjectId(m_objectTable.newObject());
    m_pageRefsCap = 0;
    m_pageRefsCount = 0;
    m_pageRefs = nullptr;
    m_page.init();
    m_resources.init(m_objectTable);
}

void Document::freeDynamicStorage()
{
    m_objectTable.freeDynamicStorage();
    if (m_pageRefs != nullptr) {
        (void)rma_free(m_pageRefs);
        m_pageRefs = nullptr;
        m_pageRefsCap = 0;
        m_pageRefsCount = 0;
    }
    m_resources.freeDynamicStorage();
}

void Document::freeResourceStorage()
{
    m_resources.freeDynamicStorage();
}

void Document::noteOutputByte()
{
    m_objectTable.noteOutputByte();
    m_page.noteOutputByte();
}

_kernel_oserror* Document::ensurePageRefCapacity()
{
    if (m_pageRefsCount < m_pageRefsCap)
        return nullptr;

    uint32_t newCap = (m_pageRefsCap == 0) ? 64 : m_pageRefsCap * 2;

    void* newBlock = nullptr;
    _kernel_oserror* err = rma_claim(newCap * sizeof(PageRef), newBlock);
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

_kernel_oserror* Document::createNewPage()
{
    _kernel_oserror* err = ensurePageRefCapacity();
    if (err != nullptr)
        return err;

    m_page.beginNewPage(m_objectTable);
    m_pageRefs[m_pageRefsCount] = PageRef(m_page.pageObject());
    m_pageRefsCount += 1;
    return nullptr;
}

_kernel_oserror* Document::registerImage(const uint8_t* jpeg,
                                         uint32_t length,
                                         uint32_t width,
                                         uint32_t height,
                                         ImageColourSpace colourSpace,
                                         PDriverWS& pdfWS,
                                         ImageRecord*& imageRecord)
{
    imageRecord = new ImageRecord(newObject(),
                                  width,
                                  height,
                                  colourSpace,
                                  jpeg,
                                  length);
    if (imageRecord == nullptr || !imageRecord->init()) {
        delete imageRecord;
        imageRecord = nullptr;
        return pdfHeapFail(pdfWS);
    }

    m_resources.addImage(imageRecord);
    return nullptr;
}

_kernel_oserror* Document::registerFont(const char* fontName,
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
        return pdfHeapFail(pdfWS);
    }

    m_resources.addFont(fontRecord);
    return nullptr;
}

} // namespace PDF
