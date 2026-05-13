#include "Core/PDriver.h"

#include "FontRecord.h"

#include "JobWS.h"
#include "ObjectTable.h"
#include "Output.h"
#include "Font/CFFBuilder.h"

#include "RLibX/Utils/Vector.h"

#include <string.h>

namespace PDF {

static MyError pdfBeginObject(JobWS& job, ObjectId objectId)
{
    MyError err;
    ObjectTable& objectTable(job.m_pdfDocument.objectTable());
    Output& output(job.output());

    if (!objectTable.setObjectOffset(objectId, output.written()))
        return MyError::OOM();

    if ((err = output.num(objectId.value())) != nullptr)
        return err;

    return output.str(" 0 obj\n");
}

static MyError pdfEndObject(Output& output)
{
    return output.str("endobj\n");
}

static MyError pdfOutputReference(ObjectId objectId, Output& output)
{
    MyError err;

    if ((err = output.num(objectId.value())) != nullptr)
        return err;

    return output.str(" 0 R");
}

static MyError pdfOutputBytes(const uint8_t* data,
                              uint32_t length,
                              Output& output)
{
    for (uint32_t i = 0; i < length; ++i) {
        MyError err = output.byte(data[i]);
        if (err)
            return err;
    }

    return nullptr;
}

FontRecord::FontRecord(ObjectId objectId,
                       uint32_t resourceId,
                       FontEncoding encoding,
                       FontProgramme programme,
                       const char* name)
    : ObjectRecord(objectId)
    , m_next(nullptr)
    , m_resourceId(resourceId)
    , m_encoding(encoding)
    , m_programme(programme)
    , m_initialName(name)
    , m_name(nullptr)
{}

FontRecord::~FontRecord()
{
    delete[] m_name;
}

bool FontRecord::init()
{
    if (m_name != nullptr)
        return true;

    size_t nameLength = strlen(m_initialName);
    m_name = new char[nameLength + 1];
    if (m_name == nullptr)
        return false;

    memcpy(m_name, m_initialName, nameLength + 1);
    m_initialName = nullptr;
    return true;
}

bool FontRecord::prepareEmbeddedData()
{
    return true;
}

Base14FontRecord::Base14FontRecord(ObjectId objectId,
                                   uint32_t resourceId,
                                   FontEncoding encoding,
                                   const char* name)
    : FontRecord(objectId,
                 resourceId,
                 encoding,
                 FontProgramme_Base14,
                 name)
{}

MyError Base14FontRecord::writeObjects(JobWS& job)
{
    MyError err;
    Output& output(job.output());

    if ((err = pdfBeginObject(job, objectId())) != nullptr)
        return err;
    if ((err = output.str("<< /Type /Font /Subtype /Type1 /BaseFont /")) != nullptr)
        return err;
    if ((err = output.str(name())) != nullptr)
        return err;
    if (usesWinAnsiEncoding()) {
        if ((err = output.str(" /Encoding /WinAnsiEncoding")) != nullptr)
            return err;
    }
    if ((err = output.str(" >>\n")) != nullptr)
        return err;

    return pdfEndObject(output);
}

Type1CFontRecord::Type1CFontRecord(ObjectId objectId,
                                   uint32_t resourceId,
                                   FontEncoding encoding,
                                   const char* name,
                                   ObjectId descriptorObjectId,
                                   ObjectId fontFileObjectId,
                                   const uint8_t* fontFileData,
                                   uint32_t fontFileLength,
                                   uint8_t firstChar,
                                   uint8_t lastChar,
                                   const int32_t* widths,
                                   const Geometry::Rect<int32_t>& bbox)
    : FontRecord(objectId,
                 resourceId,
                 encoding,
                 FontProgramme_Type1C,
                 name)
    , m_descriptorObjectId(descriptorObjectId)
    , m_fontFileObjectId(fontFileObjectId)
    , m_initialFontFileData(fontFileData)
    , m_fontFileData(nullptr)
    , m_fontFileLength(fontFileLength)
    , m_dynamicEmbedded(false)
    , m_firstChar(firstChar)
    , m_lastChar(lastChar)
    , m_bbox(bbox)
    , m_subset()
{
    for (uint32_t i = 0; i < 256; ++i)
        m_widths[i] = widths[i];
}

Type1CFontRecord::Type1CFontRecord(ObjectId objectId,
                                   uint32_t resourceId,
                                   FontEncoding encoding,
                                   const char* name,
                                   ObjectId descriptorObjectId,
                                   ObjectId fontFileObjectId)
    : FontRecord(objectId,
                 resourceId,
                 encoding,
                 FontProgramme_Type1C,
                 name)
    , m_descriptorObjectId(descriptorObjectId)
    , m_fontFileObjectId(fontFileObjectId)
    , m_initialFontFileData(nullptr)
    , m_fontFileData(nullptr)
    , m_fontFileLength(0)
    , m_dynamicEmbedded(true)
    , m_firstChar(0)
    , m_lastChar(0)
    , m_bbox(Geometry::Rect<int32_t>::makeEmpty())
    , m_subset()
{
    for (uint32_t i = 0; i < 256; ++i)
        m_widths[i] = 0;
}

Type1CFontRecord::~Type1CFontRecord()
{
    delete[] m_fontFileData;
}

bool Type1CFontRecord::init()
{
    if (!FontRecord::init())
        return false;

    if (m_fontFileLength != 0 && m_fontFileData == nullptr) {
        m_fontFileData = new uint8_t[m_fontFileLength];
        if (m_fontFileData == nullptr)
            return false;

        memcpy(m_fontFileData, m_initialFontFileData, m_fontFileLength);
        m_initialFontFileData = nullptr;
    }

    return true;
}

bool Type1CFontRecord::emptyEmbeddedSubset() const
{
    return m_dynamicEmbedded && m_subset.empty();
}

bool Type1CFontRecord::contains(uint8_t code) const
{
    return m_subset.glyphForCode(code) != nullptr;
}

bool Type1CFontRecord::prepareEmbeddedData()
{
    if (!m_dynamicEmbedded || m_fontFileData != nullptr)
        return true;

    PDFFont::CFFBuilder builder;
    if (m_subset.empty()) {
        PDFFont::GlyphMetrics metrics;
        metrics.advanceWidth = 0;
        metrics.bbox.set(0, 0, 0, 0);
        if (m_subset.addGlyph(1, ".notdef", 0, metrics) == nullptr)
            return false;
    }
    if (!builder.buildType1C(name(), m_subset))
        return false;

    for (uint32_t i = 0; i < 256; ++i)
        m_widths[i] = m_subset.width((uint8_t)i);
    m_firstChar = m_subset.firstCode();
    m_lastChar = m_subset.lastCode();

    m_bbox = m_subset.fontBBox();

    m_fontFileLength = builder.length();
    m_fontFileData = new uint8_t[m_fontFileLength];
    if (m_fontFileData == nullptr)
        return false;

    memcpy(m_fontFileData, builder.data(), m_fontFileLength);
    return true;
}

static MyError pdfOutputType1CWidths(Type1CFontRecord* rec, Output& output)
{
    MyError err;

    if ((err = output.str(" /FirstChar ")) != nullptr)
        return err;
    if ((err = output.num(rec->firstChar())) != nullptr)
        return err;
    if ((err = output.str(" /LastChar ")) != nullptr)
        return err;
    if ((err = output.num(rec->lastChar())) != nullptr)
        return err;
    if ((err = output.str(" /Widths [")) != nullptr)
        return err;

    for (uint32_t c = rec->firstChar(); c <= rec->lastChar(); ++c) {
        if (c != rec->firstChar()) {
            if ((err = output.str(' ')) != nullptr)
                return err;
        }
        if ((err = output.num(rec->width((uint8_t)c))) != nullptr)
            return err;
    }

    return output.str(']');
}

MyError Type1CFontRecord::writeObjects(JobWS& job)
{
    MyError err;
    Output& output(job.output());

    if (!prepareEmbeddedData())
        return MyError::OOM();

    if ((err = pdfBeginObject(job, objectId())) != nullptr)
        return err;
    if ((err = output.str("<< /Type /Font /Subtype /Type1 /BaseFont /")) != nullptr)
        return err;
    if ((err = output.str(name())) != nullptr)
        return err;
    if (usesWinAnsiEncoding()) {
        if ((err = output.str(" /Encoding /WinAnsiEncoding")) != nullptr)
            return err;
    }
    if ((err = pdfOutputType1CWidths(this, output)) != nullptr)
        return err;
    if ((err = output.str(" /FontDescriptor ")) != nullptr)
        return err;
    if ((err = pdfOutputReference(m_descriptorObjectId, output)) != nullptr)
        return err;
    if ((err = output.str(" >>\n")) != nullptr)
        return err;
    if ((err = pdfEndObject(output)) != nullptr)
        return err;

    if ((err = pdfBeginObject(job, m_descriptorObjectId)) != nullptr)
        return err;
    if ((err = output.str("<< /Type /FontDescriptor /FontName /")) != nullptr)
        return err;
    if ((err = output.str(name())) != nullptr)
        return err;
    if ((err = output.str(" /Flags 32 /FontBBox [")) != nullptr)
        return err;
    if ((err = output.numSpace(m_bbox.x0)) != nullptr)
        return err;
    if ((err = output.numSpace(m_bbox.y0)) != nullptr)
        return err;
    if ((err = output.numSpace(m_bbox.x1)) != nullptr)
        return err;
    if ((err = output.num(m_bbox.y1)) != nullptr)
        return err;
    if ((err = output.str(']')) != nullptr)
        return err;
    if ((err = output.str(" /ItalicAngle 0 /Ascent ")) != nullptr)
        return err;
    if ((err = output.num(m_bbox.y1)) != nullptr)
        return err;
    if ((err = output.str(" /Descent ")) != nullptr)
        return err;
    if ((err = output.num(m_bbox.y0)) != nullptr)
        return err;
    if ((err = output.str(" /CapHeight ")) != nullptr)
        return err;
    if ((err = output.num(m_bbox.y1)) != nullptr)
        return err;
    if ((err = output.str(" /StemV 80 /FontFile3 ")) != nullptr)
        return err;
    if ((err = pdfOutputReference(m_fontFileObjectId, output)) != nullptr)
        return err;
    if ((err = output.str(" >>\n")) != nullptr)
        return err;
    if ((err = pdfEndObject(output)) != nullptr)
        return err;

    if ((err = pdfBeginObject(job, m_fontFileObjectId)) != nullptr)
        return err;
    if ((err = output.str("<< /Length ")) != nullptr)
        return err;
    if ((err = output.num(m_fontFileLength)) != nullptr)
        return err;
    if ((err = output.str(" /Subtype /Type1C >>\nstream\n")) != nullptr)
        return err;
    if ((err = pdfOutputBytes(m_fontFileData, m_fontFileLength, output)) != nullptr)
        return err;
    if ((err = output.str("\nendstream\n")) != nullptr)
        return err;

    return pdfEndObject(output);
}

CIDType0CFontRecord::CIDType0CFontRecord(ObjectId objectId,
                                         uint32_t resourceId,
                                         const char* name,
                                         ObjectId descendantObjectId,
                                         ObjectId descriptorObjectId,
                                         ObjectId fontFileObjectId,
                                         ObjectId toUnicodeObjectId,
                                         const uint8_t* fontFileData,
                                         uint32_t fontFileLength,
                                         const uint16_t* cids,
                                         const int32_t* widths,
                                         const uint32_t* unicodes,
                                         uint32_t cidCount,
                                         const Geometry::Rect<int32_t>& bbox)
    : FontRecord(objectId,
                 resourceId,
                 FontEncoding_BuiltIn,
                 FontProgramme_CIDType0C,
                 name)
    , m_descendantObjectId(descendantObjectId)
    , m_descriptorObjectId(descriptorObjectId)
    , m_fontFileObjectId(fontFileObjectId)
    , m_toUnicodeObjectId(toUnicodeObjectId)
    , m_initialFontFileData(fontFileData)
    , m_initialCids(cids)
    , m_initialWidths(widths)
    , m_initialUnicodes(unicodes)
    , m_fontFileData(nullptr)
    , m_fontFileLength(fontFileLength)
    , m_dynamicEmbedded(false)
    , m_bbox(bbox)
    , m_cids(nullptr)
    , m_widths(nullptr)
    , m_unicodes(nullptr)
    , m_cidCount(cidCount)
    , m_subset()
{}

CIDType0CFontRecord::CIDType0CFontRecord(ObjectId objectId,
                                         uint32_t resourceId,
                                         const char* name,
                                         ObjectId descendantObjectId,
                                         ObjectId descriptorObjectId,
                                         ObjectId fontFileObjectId,
                                         ObjectId toUnicodeObjectId)
    : FontRecord(objectId,
                 resourceId,
                 FontEncoding_BuiltIn,
                 FontProgramme_CIDType0C,
                 name)
    , m_descendantObjectId(descendantObjectId)
    , m_descriptorObjectId(descriptorObjectId)
    , m_fontFileObjectId(fontFileObjectId)
    , m_toUnicodeObjectId(toUnicodeObjectId)
    , m_initialFontFileData(nullptr)
    , m_initialCids(nullptr)
    , m_initialWidths(nullptr)
    , m_initialUnicodes(nullptr)
    , m_fontFileData(nullptr)
    , m_fontFileLength(0)
    , m_dynamicEmbedded(true)
    , m_bbox(Geometry::Rect<int32_t>::makeEmpty())
    , m_cids(nullptr)
    , m_widths(nullptr)
    , m_unicodes(nullptr)
    , m_cidCount(0)
    , m_subset()
{}

CIDType0CFontRecord::~CIDType0CFontRecord()
{
    delete[] m_fontFileData;
    delete[] m_cids;
    delete[] m_widths;
    delete[] m_unicodes;
}

bool CIDType0CFontRecord::init()
{
    if (!FontRecord::init())
        return false;

    if (m_fontFileLength != 0 && m_fontFileData == nullptr) {
        m_fontFileData = new uint8_t[m_fontFileLength];
        if (m_fontFileData == nullptr)
            return false;

        memcpy(m_fontFileData, m_initialFontFileData, m_fontFileLength);
        m_initialFontFileData = nullptr;
    }

    if (m_cidCount != 0 && m_cids == nullptr) {
        m_cids = new uint16_t[m_cidCount];
        m_widths = new int32_t[m_cidCount];
        m_unicodes = new uint32_t[m_cidCount];
        if (m_cids == nullptr ||
            m_widths == nullptr ||
            m_unicodes == nullptr)
            return false;

        for (uint32_t i = 0; i < m_cidCount; ++i) {
            m_cids[i] = m_initialCids[i];
            m_widths[i] = m_initialWidths[i];
            m_unicodes[i] = m_initialUnicodes[i];
        }
        m_initialCids = nullptr;
        m_initialWidths = nullptr;
        m_initialUnicodes = nullptr;
    }

    return true;
}

bool CIDType0CFontRecord::emptyEmbeddedSubset() const
{
    return m_dynamicEmbedded && m_subset.empty();
}

bool CIDType0CFontRecord::contains(uint16_t cid) const
{
    if (!m_dynamicEmbedded) {
        for (uint32_t i = 0; i < m_cidCount; ++i) {
            if (m_cids[i] == cid)
                return true;
        }
        return false;
    }

    for (uint32_t i = 0; i < m_subset.glyphCount(); ++i) {
        if (m_subset.cidAt(i) == cid)
            return true;
    }

    return false;
}

bool CIDType0CFontRecord::prepareEmbeddedData()
{
    if (!m_dynamicEmbedded || m_fontFileData != nullptr)
        return true;

    PDFFont::CFFBuilder builder;
    if (m_subset.empty()) {
        PDFFont::GlyphMetrics metrics;
        metrics.advanceWidth = 0;
        metrics.bbox.set(0, 0, 0, 0);
        if (m_subset.addGlyph(1, 0, metrics) == nullptr)
            return false;
    }
    if (!builder.buildCIDType0C(name(), m_subset))
        return false;

    m_cidCount = m_subset.glyphCount();
    m_cids = new uint16_t[m_cidCount];
    m_widths = new int32_t[m_cidCount];
    m_unicodes = new uint32_t[m_cidCount];
    if (m_cids == nullptr ||
        m_widths == nullptr ||
        m_unicodes == nullptr)
        return false;

    for (uint32_t i = 0; i < m_cidCount; ++i) {
        m_cids[i] = m_subset.cidAt(i);
        m_widths[i] = m_subset.widthAt(i);
        m_unicodes[i] = m_subset.unicodeAt(i);
    }

    m_bbox = m_subset.fontBBox();

    m_fontFileLength = builder.length();
    m_fontFileData = new uint8_t[m_fontFileLength];
    if (m_fontFileData == nullptr)
        return false;

    memcpy(m_fontFileData, builder.data(), m_fontFileLength);
    return true;
}

static bool pdfAppendCMapString(RLib::Vector<uint8_t>& bytes, const char* text)
{
    while (*text != '\0') {
        if (!bytes.append((uint8_t)*text++))
            return false;
    }

    return true;
}

static bool pdfAppendCMapDecimal(RLib::Vector<uint8_t>& bytes, uint32_t value)
{
    char buffer[12];
    uint32_t pos = sizeof(buffer);
    buffer[--pos] = '\0';

    do {
        buffer[--pos] = (char)('0' + (value % 10));
        value /= 10;
    } while (value != 0);

    return pdfAppendCMapString(bytes, buffer + pos);
}

static bool pdfAppendCMapHex4(RLib::Vector<uint8_t>& bytes, uint32_t value)
{
    static const char* hex = "0123456789ABCDEF";

    if (!bytes.append('<'))
        return false;
    for (int shift = 12; shift >= 0; shift -= 4) {
        if (!bytes.append((uint8_t)hex[(value >> shift) & 0xf]))
            return false;
    }

    return bytes.append('>');
}

static bool pdfAppendCMapUTF16(RLib::Vector<uint8_t>& bytes, uint32_t value)
{
    static const char* hex = "0123456789ABCDEF";

    uint16_t words[2];
    uint32_t wordCount = 1;
    if (value <= 0xffff) {
        words[0] = (uint16_t)value;
    } else if (value <= 0x10ffff) {
        value -= 0x10000;
        words[0] = (uint16_t)(0xd800 + (value >> 10));
        words[1] = (uint16_t)(0xdc00 + (value & 0x3ff));
        wordCount = 2;
    } else {
        return false;
    }

    if (!bytes.append('<'))
        return false;
    for (uint32_t word = 0; word < wordCount; ++word) {
        uint16_t value16 = words[word];
        for (int shift = 12; shift >= 0; shift -= 4) {
            if (!bytes.append((uint8_t)hex[(value16 >> shift) & 0xf]))
                return false;
        }
    }

    return bytes.append('>');
}

static bool pdfBuildToUnicodeCMap(CIDType0CFontRecord* rec,
                                  RLib::Vector<uint8_t>& bytes)
{
    if (!pdfAppendCMapString(bytes,
                             "/CIDInit /ProcSet findresource begin\n"
                             "12 dict begin\n"
                             "begincmap\n"
                             "/CIDSystemInfo << /Registry (PDriverPDF) /Ordering (UCS) /Supplement 0 >> def\n"
                             "/CMapName /PDriverPDF-UTF16 def\n"
                             "/CMapType 2 def\n"
                             "1 begincodespacerange\n"
                             "<0000> <FFFF>\n"
                             "endcodespacerange\n"))
        return false;

    uint32_t index = 0;
    while (index < rec->cidCount()) {
        uint32_t group = rec->cidCount() - index;
        if (group > 100)
            group = 100;

        if (!pdfAppendCMapDecimal(bytes, group) ||
            !pdfAppendCMapString(bytes, " beginbfchar\n"))
            return false;

        for (uint32_t i = 0; i < group; ++i) {
            uint32_t entry = index + i;
            if (!pdfAppendCMapHex4(bytes, rec->cidAt(entry)) ||
                !bytes.append(' ') ||
                !pdfAppendCMapUTF16(bytes, rec->unicodeAt(entry)) ||
                !bytes.append('\n'))
                return false;
        }

        if (!pdfAppendCMapString(bytes, "endbfchar\n"))
            return false;

        index += group;
    }

    return pdfAppendCMapString(bytes,
                               "endcmap\n"
                               "CMapName currentdict /CMap defineresource pop\n"
                               "end\n"
                               "end\n");
}

static MyError pdfOutputCIDWidths(CIDType0CFontRecord* rec, Output& output)
{
    MyError err;
    if ((err = output.str(" /W [")) != nullptr)
        return err;

    for (uint32_t i = 0; i < rec->cidCount(); ++i) {
        if (i != 0) {
            if ((err = output.str(' ')) != nullptr)
                return err;
        }
        if ((err = output.num((uint32_t)rec->cidAt(i))) != nullptr)
            return err;
        if ((err = output.str(" [")) != nullptr)
            return err;
        if ((err = output.num(rec->widthAt(i))) != nullptr)
            return err;
        if ((err = output.str(']')) != nullptr)
            return err;
    }

    return output.str(']');
}

MyError CIDType0CFontRecord::writeObjects(JobWS& job)
{
    MyError err;
    Output& output(job.output());

    if (!prepareEmbeddedData())
        return MyError::OOM();

    if ((err = pdfBeginObject(job, objectId())) != nullptr)
        return err;
    if ((err = output.str("<< /Type /Font /Subtype /Type0 /BaseFont /")) != nullptr)
        return err;
    if ((err = output.str(name())) != nullptr)
        return err;
    if ((err = output.str(" /Encoding /Identity-H /DescendantFonts [")) != nullptr)
        return err;
    if ((err = pdfOutputReference(m_descendantObjectId, output)) != nullptr)
        return err;
    if ((err = output.str("] /ToUnicode ")) != nullptr)
        return err;
    if ((err = pdfOutputReference(m_toUnicodeObjectId, output)) != nullptr)
        return err;
    if ((err = output.str(" >>\n")) != nullptr)
        return err;
    if ((err = pdfEndObject(output)) != nullptr)
        return err;

    if ((err = pdfBeginObject(job, m_descendantObjectId)) != nullptr)
        return err;
    if ((err = output.str("<< /Type /Font /Subtype /CIDFontType0 /BaseFont /")) != nullptr)
        return err;
    if ((err = output.str(name())) != nullptr)
        return err;
    if ((err = output.str(" /CIDSystemInfo << /Registry (Adobe) /Ordering (Identity) /Supplement 0 >>")) != nullptr)
        return err;
    if ((err = output.str(" /FontDescriptor ")) != nullptr)
        return err;
    if ((err = pdfOutputReference(m_descriptorObjectId, output)) != nullptr)
        return err;
    if ((err = pdfOutputCIDWidths(this, output)) != nullptr)
        return err;
    if ((err = output.str(" >>\n")) != nullptr)
        return err;
    if ((err = pdfEndObject(output)) != nullptr)
        return err;

    if ((err = pdfBeginObject(job, m_descriptorObjectId)) != nullptr)
        return err;
    if ((err = output.str("<< /Type /FontDescriptor /FontName /")) != nullptr)
        return err;
    if ((err = output.str(name())) != nullptr)
        return err;
    if ((err = output.str(" /Flags 32 /FontBBox [")) != nullptr)
        return err;
    if ((err = output.numSpace(m_bbox.x0)) != nullptr)
        return err;
    if ((err = output.numSpace(m_bbox.y0)) != nullptr)
        return err;
    if ((err = output.numSpace(m_bbox.x1)) != nullptr)
        return err;
    if ((err = output.num(m_bbox.y1)) != nullptr)
        return err;
    if ((err = output.str("] /ItalicAngle 0 /Ascent ")) != nullptr)
        return err;
    if ((err = output.num(m_bbox.y1)) != nullptr)
        return err;
    if ((err = output.str(" /Descent ")) != nullptr)
        return err;
    if ((err = output.num(m_bbox.y0)) != nullptr)
        return err;
    if ((err = output.str(" /CapHeight ")) != nullptr)
        return err;
    if ((err = output.num(m_bbox.y1)) != nullptr)
        return err;
    if ((err = output.str(" /StemV 80 /FontFile3 ")) != nullptr)
        return err;
    if ((err = pdfOutputReference(m_fontFileObjectId, output)) != nullptr)
        return err;
    if ((err = output.str(" >>\n")) != nullptr)
        return err;
    if ((err = pdfEndObject(output)) != nullptr)
        return err;

    if ((err = pdfBeginObject(job, m_fontFileObjectId)) != nullptr)
        return err;
    if ((err = output.str("<< /Length ")) != nullptr)
        return err;
    if ((err = output.num(m_fontFileLength)) != nullptr)
        return err;
    if ((err = output.str(" /Subtype /CIDFontType0C >>\nstream\n")) != nullptr)
        return err;
    if ((err = pdfOutputBytes(m_fontFileData, m_fontFileLength, output)) != nullptr)
        return err;
    if ((err = output.str("\nendstream\n")) != nullptr)
        return err;
    if ((err = pdfEndObject(output)) != nullptr)
        return err;

    RLib::Vector<uint8_t> cmap;
    if (!pdfBuildToUnicodeCMap(this, cmap))
        return MyError::OOM();

    if ((err = pdfBeginObject(job, m_toUnicodeObjectId)) != nullptr)
        return err;
    if ((err = output.str("<< /Length ")) != nullptr)
        return err;
    if ((err = output.num(cmap.size())) != nullptr)
        return err;
    if ((err = output.str(" >>\nstream\n")) != nullptr)
        return err;
    if ((err = pdfOutputBytes(cmap.data(), cmap.size(), output)) != nullptr)
        return err;
    if ((err = output.str("\nendstream\n")) != nullptr)
        return err;

    return pdfEndObject(output);
}

} // namespace PDF
