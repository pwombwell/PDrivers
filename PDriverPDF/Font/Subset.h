#ifndef PDRIVERPDF_FONT_SUBSET_H
#define PDRIVERPDF_FONT_SUBSET_H

#include "RLib/Geometry.h"
#include "RLibX/Utils/Vector.h"

namespace PDFFont {

enum GlyphPathOpType
{
    GlyphPathOp_MoveTo,
    GlyphPathOp_LineTo,
    GlyphPathOp_CurveTo,
    GlyphPathOp_ClosePath
};

struct GlyphPathOp
{
    GlyphPathOpType          type;
    Geometry::Point<int32_t> p1;
    Geometry::Point<int32_t> p2;
    Geometry::Point<int32_t> p3;
};

class GlyphPath
{
public:
    bool moveTo(int32_t x, int32_t y);
    bool lineTo(int32_t x, int32_t y);
    bool curveTo(int32_t x1, int32_t y1,
                 int32_t x2, int32_t y2,
                 int32_t x3, int32_t y3);
    bool closePath();

    uint32_t count() const { return m_ops.size(); }
    const GlyphPathOp& op(uint32_t index) const { return m_ops[index]; }

private:
    bool append(GlyphPathOpType type,
                int32_t x1, int32_t y1,
                int32_t x2, int32_t y2,
                int32_t x3, int32_t y3);

    RLib::Vector<GlyphPathOp> m_ops;
};

struct GlyphMetrics
{
    int32_t                  advanceWidth;
    Geometry::Rect<int32_t>  bbox;
};

class Glyph
{
public:
    Glyph(char* name, uint16_t sid, const GlyphMetrics& metrics);
    ~Glyph();

    const char* name() const { return m_name; }
    uint16_t sid() const { return m_sid; }
    const GlyphMetrics& metrics() const { return m_metrics; }
    GlyphPath& path() { return m_path; }
    const GlyphPath& path() const { return m_path; }

private:
    Glyph(const Glyph&);
    Glyph& operator=(const Glyph&);

    char*        m_name;
    uint16_t     m_sid;
    GlyphMetrics m_metrics;
    GlyphPath    m_path;
};

class SubsetCodeMap
{
public:
    SubsetCodeMap();

    bool add(uint8_t code, Glyph* glyph, uint32_t index);
    Glyph* glyphForCode(uint8_t code) const { return m_codeToGlyph[code]; }
    uint8_t codeAt(uint32_t index) const { return m_codes[index]; }
    uint8_t firstCode() const { return m_firstCode; }
    uint8_t lastCode() const { return m_lastCode; }

private:
    Glyph*  m_codeToGlyph[256];
    uint8_t m_codes[256];
    uint8_t m_firstCode;
    uint8_t m_lastCode;
};

class Subset
{
public:
    Subset();
    ~Subset();

    Glyph* addGlyph(uint8_t code,
                    const char* name,
                    uint16_t sid,
                    const GlyphMetrics& metrics);

    uint32_t glyphCount() const { return m_glyphCount; }
    uint8_t codeAt(uint32_t index) const { return m_codeMap.codeAt(index); }
    const Glyph* glyphAt(uint32_t index) const { return m_glyphs[index]; }
    const Glyph* glyphForCode(uint8_t code) const { return m_codeMap.glyphForCode(code); }

    bool empty() const { return m_glyphCount == 0; }
    uint8_t firstCode() const { return m_codeMap.firstCode(); }
    uint8_t lastCode() const { return m_codeMap.lastCode(); }
    int32_t width(uint8_t code) const;

    int32_t defaultWidth() const;
    void fontBBox(int32_t& x0, int32_t& y0, int32_t& x1, int32_t& y1) const;

private:
    SubsetCodeMap m_codeMap;
    Glyph*        m_glyphs[256];
    uint32_t      m_glyphCount;
};

} // namespace PDFFont

#endif
