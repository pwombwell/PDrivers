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
{}

ObjectId ObjectTable::newObject()
{
    ObjectId objectId(m_nextObject);
    m_nextObject += 1;
    return objectId;
}

bool ObjectTable::setObjectOffset(ObjectId objectId, size_t offset)
{
    // Object IDs are 1-based, so index 0 is unused. The objectId is likely
    // to be the next slot, but it may not be - populate gaps with 0.
    while (m_offsets.size() < objectId.value()) {
        if (!m_offsets.append(0))
            return false;
    }

    if (m_offsets.size() == objectId.value())
        return m_offsets.append(offset);

    m_offsets[objectId.value()] = offset;

    return true;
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
    , m_resources(m_objectTable)
{}

Document::~Document()
{}

MyError Document::createNewPage()
{
    m_currentPage.beginNewPage(m_objectTable);

    if (!m_pageRefs.append(PageRef(m_currentPage.pageObject())))
        return MyError::OOM();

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

ImageRecord* Document::registerImage(uint32_t width, uint32_t height,
                                     ImageColourSpace colourSpace,
                                     uint32_t bitsPerComponent,
                                     const uint8_t* data, uint32_t length,
                                     const uint8_t* palette,
                                     uint32_t paletteLength,
                                     bool imageMask,
                                     ObjectId mask,
                                     ObjectId softMask)
{
    ImageRecord* imageRecord;

    imageRecord = new ImageRecord(newObject(),
                                  width,
                                  height,
                                  colourSpace,
                                  bitsPerComponent,
                                  data,
                                  length,
                                  palette,
                                  paletteLength,
                                  imageMask,
                                  mask,
                                  softMask);
    if (imageRecord == nullptr || !imageRecord->init()) {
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
