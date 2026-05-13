#ifndef PDRIVERPDF_FONT_RISCOSFONTFACE_H
#define PDRIVERPDF_FONT_RISCOSFONTFACE_H

#include "FontFace.h"
#include "RLib/Font/FindTransform.h"

namespace PDFFont {

class CIDSubset;

class FileBuffer
{
public:
    FileBuffer();
    ~FileBuffer();

    bool load(const char* path);

    const uint8_t* data() const { return m_data; }
    uint32_t length() const { return m_length; }
    bool empty() const { return m_data == nullptr || m_length == 0; }

private:
    FileBuffer(const FileBuffer&);
    FileBuffer& operator=(const FileBuffer&);

    uint8_t* m_data;
    uint32_t m_length;
};

class RiscosFontFace : public FontFace
{
public:
    RiscosFontFace();

    bool load(const char* directory);
    bool load(const char* directory, uint32_t encoding);
    void clearTransform();
    bool transformUsed() const { return m_transformUsed; }
    const Font::FindTransform& transform() const { return m_transform; }
    const char* resolvedDirectory() const { return m_resolvedDirectory; }

    virtual bool addGlyphToSubset(uint32_t sourceCode,
                                  uint8_t subsetCode,
                                  const char* name,
                                  uint16_t sid,
                                  Subset& subset) const;
    bool addBlankGlyphToSubset(uint32_t sourceCode,
                               uint8_t subsetCode,
                               const char* name,
                               uint16_t sid,
                               Subset& subset) const;
    bool addGlyphToCIDSubset(uint32_t sourceCode,
                             uint16_t cid,
                             uint32_t unicode,
                             CIDSubset& subset) const;
    bool addBlankGlyphToCIDSubset(uint32_t sourceCode,
                                  uint16_t cid,
                                  uint32_t unicode,
                                  CIDSubset& subset) const;

    int32_t designSize() const { return m_designSize; }
    uint32_t glyphChunkCount() const { return m_chunkCount; }

private:
    RiscosFontFace(const RiscosFontFace&);
    RiscosFontFace& operator=(const RiscosFontFace&);

    bool loadFirstExisting(FileBuffer& buffer,
                           const char* directory,
                           const char* leaf1,
                           const char* leaf2,
                           const char* leaf3,
                           const char* leaf4) const;
    bool loadResolved(const char* directory, uint32_t encoding, uint32_t depth);
    bool loadAliasedOutlines(const char* directory,
                             const char* leaf1,
                             const char* leaf2,
                             const char* leaf3,
                             const char* leaf4,
                             uint32_t depth);

    bool readGlyphPath(uint32_t sourceCode,
                       GlyphMetrics& metrics,
                       GlyphPath& path) const;

    int32_t scaled(int32_t value) const;
    int32_t widthForCode(uint32_t sourceCode) const;
    const uint8_t* charData(uint32_t sourceCode,
                            uint32_t& chunkEnd) const;

    FileBuffer      m_outlines;
    FileBuffer      m_metrics;
    uint8_t         m_outlineVersion;
    int32_t         m_designSize;
    uint32_t        m_chunkIndexOffset;
    uint32_t        m_chunkCount;
    uint32_t        m_metricMapOffset;
    uint32_t        m_metricMapSize;
    uint32_t        m_metricWidthsOffset;
    uint32_t        m_metricCharCount;
    bool            m_transformUsed;
    Font::FindTransform m_transform;
    char            m_resolvedDirectory[768];
};

} // namespace PDFFont

#endif
