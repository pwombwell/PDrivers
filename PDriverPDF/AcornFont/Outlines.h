#ifndef PDRIVERPDF_ACORNFONT_OUTLINESFILE_H
#define PDRIVERPDF_ACORNFONT_OUTLINESFILE_H

#include "RLib/Geometry/Point.h"
#include "RLibX/Utils/String.h"

namespace AcornFont {


struct ChunkHeader
{
    uint32_t flags;
};

class Outlines
{
public:
    Outlines();
    ~Outlines();

    struct Header;
    struct HeaderV8;
    class GlyphData;

    enum GlyphFlag
    {
        GlyphFlag_12BitCoords = 1u << 0,
        GlyphFlag_Outline = 1u << 3,
        GlyphFlag_Composite = 1u << 4,
        GlyphFlag_Accent = 1u << 5,
        GlyphFlag_16BitCodes = 1u << 6
    };

    enum GlyphDrawOp
    {
        GlyphDrawOp_End,
        GlyphDrawOp_MoveTo,
        GlyphDrawOp_LineTo,
        GlyphDrawOp_CurveTo
    };

    typedef Geometry::Point<int32_t> GlyphPoint;

    struct GlyphBounds
    {
        int32_t x0;
        int32_t y0;
        int32_t width;
        int32_t height;
    };

    struct CompositeReference
    {
        uint32_t sourceCode;
        GlyphPoint offset;
    };

    bool load(const char* path);
    void swap(Outlines& other);

    uint8_t version() const { return m_version; }
    int32_t designSize() const { return m_designSize; }
    uint32_t glyphChunkCount() const { return m_chunkCount; }
    bool usesNonZeroWinding() const { return m_nonZeroWinding; }
    const Utils::String& sourcePath() const { return m_sourcePath; }

    GlyphData glyphData(uint32_t sourceCode) const;
    const uint8_t* charData(uint32_t sourceCode, uint32_t& chunkEnd) const;

private:
    Outlines(const Outlines&);
    Outlines& operator=(const Outlines&);

    struct GlyphEntry
    {
        GlyphEntry() : offset(0), length(0) {}

        uint32_t offset;
        uint32_t length;
    };

    void clear();
    bool reserveGlyphData(uint32_t capacity);
    bool appendGlyphData(uint32_t sourceCode,
                         const uint8_t* data,
                         uint32_t length);

    GlyphEntry* m_glyphs;
    uint32_t    m_glyphCount;
    uint8_t*    m_glyphData;
    uint32_t    m_glyphDataLength;
    uint32_t    m_glyphDataCapacity;
    uint8_t     m_version;
    int32_t     m_designSize;
    uint32_t    m_chunkCount;
    bool        m_nonZeroWinding;
    Utils::String m_sourcePath;

public: // norcroft namespace bug. bah.
    class GlyphData
    {
    public:
        class PathCursor
        {
        public:
            PathCursor()
                : m_ptr(nullptr)
                , m_end(nullptr)
                , m_twelveBitCoords(false)
            {}

            PathCursor(const uint8_t* ptr,
                       const uint8_t* end,
                       bool twelveBitCoords)
                : m_ptr(ptr)
                , m_end(end)
                , m_twelveBitCoords(twelveBitCoords)
            {}

            bool next(GlyphDrawOp& op,
                      GlyphPoint& p1,
                      GlyphPoint& p2,
                      GlyphPoint& p3,
                      uint8_t& opByte);

            const uint8_t* ptr() const { return m_ptr; }
            const uint8_t* end() const { return m_end; }

        private:
            bool getPoint(GlyphPoint& point);
            bool getByte(uint8_t& byte);

            const uint8_t* m_ptr;
            const uint8_t* m_end;
            bool           m_twelveBitCoords;
        };

        GlyphData()
            : m_data(nullptr)
            , m_end(nullptr)
        {}

        GlyphData(const uint8_t* data, const uint8_t* end)
            : m_data(data)
            , m_end(end)
        {}

        bool valid() const { return m_data != nullptr; }
        const uint8_t* data() const { return m_data; }
        const uint8_t* end() const { return m_end; }
        uint8_t flags() const { return valid() ? *m_data : 0; }
        const uint8_t* body() const { return valid() ? m_data + 1 : nullptr; }
        uint32_t length() const { return valid() ? uint32_t(m_end - m_data) : 0; }

        bool uses12BitCoords() const { return (flags() & GlyphFlag_12BitCoords) != 0; }
        bool hasOutline() const { return (flags() & GlyphFlag_Outline) != 0; }
        bool hasComposite() const { return (flags() & GlyphFlag_Composite) != 0; }
        bool hasAccent() const { return (flags() & GlyphFlag_Accent) != 0; }
        bool has16BitCodes() const { return (flags() & GlyphFlag_16BitCodes) != 0; }

        bool readBounds(GlyphBounds& bounds) const;
        bool readInitialCompositeReferences(CompositeReference& base,
                                            bool& hasBase,
                                            CompositeReference& accent,
                                            bool& hasAccent) const;
        bool readCompositeInclusion(const uint8_t*& ptr,
                                    CompositeReference& ref,
                                    bool& finished) const;
        PathCursor pathCursor() const;

    private:
        uint32_t coordBytes() const { return uses12BitCoords() ? 3 : 2; }
        uint32_t codeBytes() const { return has16BitCodes() ? 2 : 1; }

        bool readCode(const uint8_t*& ptr, uint32_t& code) const;
        bool readPoint(const uint8_t*& ptr, GlyphPoint& point) const;
        const uint8_t* outlineData() const;

        const uint8_t* m_data;
        const uint8_t* m_end;
    };

    struct Header
    {
        char     tag[4];
        uint8_t  bitsPerPixel;
        uint8_t  version;
        uint16_t designSize;
        int16_t  x0;
        int16_t  y0;
        int16_t  width;
        int16_t  height;
    };
    ASSERT_RISCOS_WORDS(Header, 4);
    ASSERT_HOST_MATCHES_WORDS(Header, 4);

    struct HeaderV8
    {
        uint32_t chunkIndexOffset;
        uint32_t chunkCount;
        uint32_t scaffoldIndexCount;
        uint32_t scaffoldFlags;
        uint32_t reserved[5];
    };
    ASSERT_RISCOS_WORDS(HeaderV8, 9);
    ASSERT_HOST_MATCHES_WORDS(HeaderV8, 9);
};

} // namespace AcornFont

#endif
