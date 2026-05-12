#include "Core/PDriver.h"

#include "Document.h"
#include "FontRecord.h"
#include "PageRef.h"

#include "Core/MsgCode.h"
#include "Core/OS.h"
#include "Core/Workspace.h"
#include "Font/CFFBuilder.h"
#include "Font/CIDSubset.h"
#include "Font/Subset.h"
#include "GlobalWS.h"

#include "RLibX/Utils/Vector.h"

#include <string.h>

namespace PDF {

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
                               FontRecord*& fontRecord)
{
    fontRecord = m_resources.findFont(fontName, encoding, FontProgram_Base14);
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

MyError Document::registerSyntheticType1CFont(const char* fontName,
                                              FontEncoding encoding,
                                              FontRecord*& fontRecord)
{
    PDFFont::GlyphMetrics metrics;
    metrics.advanceWidth = 600;
    metrics.bbox.set(0, 0, 600, 700);

    PDFFont::Subset subset;
    PDFFont::Glyph* glyph = subset.addGlyph('A', "A", 34, metrics);
    if (glyph == nullptr)
        return MyError::OOM();

    if (!glyph->path().moveTo(50, 0) ||
        !glyph->path().lineTo(550, 0) ||
        !glyph->path().lineTo(550, 700) ||
        !glyph->path().lineTo(50, 700) ||
        !glyph->path().lineTo(50, 0) ||
        !glyph->path().closePath())
        return MyError::OOM();

    return registerType1CFont(fontName, encoding, subset, fontRecord);
}

MyError Document::registerType1CFont(const char* fontName,
                                     FontEncoding encoding,
                                     const PDFFont::Subset& subset,
                                     FontRecord*& fontRecord)
{
    fontRecord = m_resources.findFont(fontName, encoding, FontProgram_Type1C);
    if (fontRecord != nullptr)
        return nullptr;

    PDFFont::CFFBuilder builder;
    if (!builder.buildType1C(fontName, subset))
        return MyError::OOM();

    int32_t widths[256];
    for (uint32_t i = 0; i < 256; ++i)
        widths[i] = subset.width((uint8_t)i);

    int32_t bboxX0;
    int32_t bboxY0;
    int32_t bboxX1;
    int32_t bboxY1;
    subset.fontBBox(bboxX0, bboxY0, bboxX1, bboxY1);

    fontRecord = new FontRecord(newObject(),
                                m_resources.newFontResourceId(),
                                encoding,
                                fontName,
                                newObject(),
                                newObject(),
                                builder.data(),
                                builder.length(),
                                subset.firstCode(),
                                subset.lastCode(),
                                widths,
                                bboxX0,
                                bboxY0,
                                bboxX1,
                                bboxY1);
    if (fontRecord == nullptr || !fontRecord->init()) {
        delete fontRecord;
        fontRecord = nullptr;
        return MyError::OOM();
    }

    m_resources.addFont(fontRecord);
    return nullptr;
}

MyError Document::registerDynamicType1CFont(const char* fontName,
                                            FontEncoding encoding,
                                            FontRecord*& fontRecord)
{
    fontRecord = m_resources.findFont(fontName, encoding, FontProgram_Type1C);
    if (fontRecord != nullptr)
        return nullptr;

    fontRecord = new FontRecord(newObject(),
                                m_resources.newFontResourceId(),
                                encoding,
                                fontName,
                                newObject(),
                                newObject());
    if (fontRecord == nullptr || !fontRecord->init()) {
        delete fontRecord;
        fontRecord = nullptr;
        return MyError::OOM();
    }

    m_resources.addFont(fontRecord);
    return nullptr;
}

MyError Document::registerCIDType0CFont(const char* fontName,
                                        const PDFFont::CIDSubset& subset,
                                        FontRecord*& fontRecord)
{
    fontRecord = m_resources.findFont(fontName, FontEncoding_BuiltIn, FontProgram_CIDType0C);
    if (fontRecord != nullptr)
        return nullptr;

    PDFFont::CFFBuilder builder;
    if (!builder.buildCIDType0C(fontName, subset))
        return MyError::OOM();

    RLib::Vector<uint16_t> cids;
    RLib::Vector<int32_t> widths;
    RLib::Vector<uint32_t> unicodes;
    if (!cids.reserve(subset.glyphCount()) ||
        !widths.reserve(subset.glyphCount()) ||
        !unicodes.reserve(subset.glyphCount()))
        return MyError::OOM();

    for (uint32_t i = 0; i < subset.glyphCount(); ++i) {
        if (!cids.append(subset.cidAt(i)) ||
            !widths.append(subset.widthAt(i)) ||
            !unicodes.append(subset.unicodeAt(i)))
            return MyError::OOM();
    }

    int32_t bboxX0;
    int32_t bboxY0;
    int32_t bboxX1;
    int32_t bboxY1;
    subset.fontBBox(bboxX0, bboxY0, bboxX1, bboxY1);

    fontRecord = new FontRecord(newObject(),
                                m_resources.newFontResourceId(),
                                fontName,
                                newObject(),
                                newObject(),
                                newObject(),
                                newObject(),
                                builder.data(),
                                builder.length(),
                                cids.data(),
                                widths.data(),
                                unicodes.data(),
                                subset.glyphCount(),
                                bboxX0,
                                bboxY0,
                                bboxX1,
                                bboxY1);
    if (fontRecord == nullptr || !fontRecord->init()) {
        delete fontRecord;
        fontRecord = nullptr;
        return MyError::OOM();
    }

    m_resources.addFont(fontRecord);
    return nullptr;
}

MyError Document::registerDynamicCIDType0CFont(const char* fontName,
                                               FontRecord*& fontRecord)
{
    fontRecord = m_resources.findFont(fontName, FontEncoding_BuiltIn, FontProgram_CIDType0C);
    if (fontRecord != nullptr)
        return nullptr;

    fontRecord = new FontRecord(newObject(),
                                m_resources.newFontResourceId(),
                                fontName,
                                newObject(),
                                newObject(),
                                newObject(),
                                newObject());
    if (fontRecord == nullptr || !fontRecord->init()) {
        delete fontRecord;
        fontRecord = nullptr;
        return MyError::OOM();
    }

    m_resources.addFont(fontRecord);
    return nullptr;
}

} // namespace PDF
