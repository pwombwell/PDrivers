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

void PdfImageRegistry::init()
{
    m_head = nullptr;
}

void PdfImageRegistry::freeDynamicStorage()
{
    PdfImageRecord* image = m_head;
    m_head = nullptr;

    while (image != nullptr) {
        PdfImageRecord* next = image->next();
        delete image;
        image = next;
    }
}

void PdfImageRegistry::addHead(PdfImageRecord* image)
{
    image->m_next = m_head;
    m_head = image;
}

void PdfFontRegistry::init()
{
    m_head = nullptr;
    m_nextResourceId = 1;
}

void PdfFontRegistry::freeDynamicStorage()
{
    PdfFontRecord* font = m_head;
    m_head = nullptr;

    while (font != nullptr) {
        PdfFontRecord* next = font->next();
        delete font;
        font = next;
    }
}

void PdfFontRegistry::addHead(PdfFontRecord* font)
{
    font->m_next = m_head;
    m_head = font;
}

PdfFontRecord* PdfFontRegistry::find(const char* fontName, PdfFontEncoding encoding) const
{
    PdfFontRecord* font = m_head;
    while (font != nullptr) {
        if (font->encoding() == encoding && strcmp(font->name(), fontName) == 0)
            return font;

        font = font->next();
    }

    return nullptr;
}

uint32_t PdfFontRegistry::newResourceId()
{
    uint32_t resourceId = m_nextResourceId;
    m_nextResourceId += 1;
    return resourceId;
}

void PdfObjectTable::init()
{
    m_fileOffset = 0;
    m_nextObject = 1;
    m_offsetsCap = 0;
    m_offsetsCount = 0;
    m_offsets = nullptr;
}

void PdfObjectTable::freeDynamicStorage()
{
    if (m_offsets != nullptr) {
        (void)rma_free(m_offsets);
        m_offsets = nullptr;
        m_offsetsCap = 0;
        m_offsetsCount = 0;
    }
}

PdfObjectId PdfObjectTable::newObject()
{
    PdfObjectId objectId(m_nextObject);
    m_nextObject += 1;
    return objectId;
}

_kernel_oserror* PdfObjectTable::ensureOffsetCapacity(PdfObjectId objectId)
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

void PdfObjectTable::setObjectOffset(PdfObjectId objectId, uint32_t offset)
{
    m_offsets[objectId.value()] = offset;
}

void PdfPage::init()
{
    m_pageObject = PdfPageObjectId();
    m_contentsObject = PdfContentsObjectId();
    m_lengthObject = PdfLengthObjectId();
    m_streamLength = 0;
    m_streamOpen = 0;
    m_inContent = 0;
    m_inPage = 0;
    m_padFlags = 0;
}

void PdfPage::beginNewPage(PdfObjectTable& objectTable)
{
    init();
    m_pageObject = PdfPageObjectId(objectTable.newObject());
    m_contentsObject = PdfContentsObjectId(objectTable.newObject());
    m_lengthObject = PdfLengthObjectId(objectTable.newObject());
}

void PdfPage::beginStream()
{
    m_streamLength = 0;
    m_streamOpen = 1;
    m_inPage = 1;
}

void PdfPage::endStream()
{
    m_streamOpen = 0;
    m_inPage = 0;
}

void PdfPage::noteOutputByte()
{
    if (m_streamOpen != 0)
        m_streamLength += 1;
}

void PdfResources::init(PdfObjectTable& objectTable)
{
    m_resourcesObject = PdfResourcesObjectId(objectTable.newObject());
    m_fonts.init();
    m_images.init();
}

void PdfResources::freeDynamicStorage()
{
    m_fonts.freeDynamicStorage();
    m_images.freeDynamicStorage();
}

void PdfDocument::init()
{
    m_objectTable.init();
    m_pagesRootObject = PdfPagesRootObjectId(m_objectTable.newObject());
    m_catalogObject = PdfCatalogObjectId(m_objectTable.newObject());
    m_pageRefsCap = 0;
    m_pageRefsCount = 0;
    m_pageRefs = nullptr;
    m_page.init();
    m_resources.init(m_objectTable);
}

void PdfDocument::freeDynamicStorage()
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

void PdfDocument::freeResourceStorage()
{
    m_resources.freeDynamicStorage();
}

void PdfDocument::noteOutputByte()
{
    m_objectTable.noteOutputByte();
    m_page.noteOutputByte();
}

_kernel_oserror* PdfDocument::ensurePageRefCapacity()
{
    if (m_pageRefsCount < m_pageRefsCap)
        return nullptr;

    uint32_t newCap = (m_pageRefsCap == 0) ? 64 : m_pageRefsCap * 2;

    void* newBlock = nullptr;
    _kernel_oserror* err = rma_claim(newCap * sizeof(PdfPageRef), newBlock);
    if (err != nullptr)
        return err;

    if (m_pageRefs != nullptr) {
        memcpy(newBlock, m_pageRefs, m_pageRefsCap * sizeof(PdfPageRef));
        (void)rma_free(m_pageRefs);
    }

    m_pageRefs = (PdfPageRef*)newBlock;
    m_pageRefsCap = newCap;
    return nullptr;
}

_kernel_oserror* PdfDocument::createNewPage()
{
    _kernel_oserror* err = ensurePageRefCapacity();
    if (err != nullptr)
        return err;

    m_page.beginNewPage(m_objectTable);
    m_pageRefs[m_pageRefsCount] = PdfPageRef(m_page.pageObject());
    m_pageRefsCount += 1;
    return nullptr;
}

_kernel_oserror* PdfDocument::registerImage(const uint8_t* jpeg,
                                            uint32_t length,
                                            uint32_t width,
                                            uint32_t height,
                                            PdfImageColourSpace colourSpace,
                                            PDriverWS& pdfWS,
                                            PdfImageRecord*& imageRecord)
{
    imageRecord = new PdfImageRecord(newObject(),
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

_kernel_oserror* PdfDocument::registerFont(const char* fontName,
                                           PdfFontEncoding encoding,
                                           PDriverWS& pdfWS,
                                           PdfFontRecord*& fontRecord)
{
    fontRecord = m_resources.findFont(fontName, encoding);
    if (fontRecord != nullptr)
        return nullptr;

    fontRecord = new PdfFontRecord(newObject(),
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
