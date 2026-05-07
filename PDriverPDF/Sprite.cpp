#include "Core/PDriver.h"

#include "Sprite.h"
#include "Colour.h"
#include "GlobalWS.h"
#include "JobWS.h"
#include "Output.h"
#include "PDriverPDF.h"
#include "Private.h"

#include "Common/ColTrans.h"
#include "Common/Sprite.h"

#include "Core/Colour.h"
#include "Core/InterceptColTrans.h"
#include "Core/Constants.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include <stddef.h>

static uint32_t sprite_ror(uint32_t value, uint32_t shift) {
    shift &= 31u;
    if (shift == 0u) {
        return value;
    }
    return (value >> shift) | (value << (32u - shift));
}

static MyError sprite_translateby(int32_t dx,
                                          int32_t dy,
                                  Output& output)
{
    if ((dx | dy) == 0)
        return nullptr;

    MyError err = output.numSpace(1);
    if (err)
        return err;

    if ((err = output.numSpace(0)) != nullptr)
        return err;
    if ((err = output.numSpace(0)) != nullptr)
        return err;
    if ((err = output.numSpace(1)) != nullptr)
        return err;
    if ((err = output.numSpace(dx)) != nullptr)
        return err;
    if ((err = output.numSpace(dy)) != nullptr)
        return err;
    return output.str("cm\n");
}

static MyError sprite_do_image(PDF::ImageRecord& imageRecord, Output& output)
{
    MyError err;
    if ((err = output.str("/Im")) != nullptr)
        return err;
    if ((err = output.num(imageRecord.objectId().value())) != nullptr)
        return err;
    return output.str(" Do\n");
}

static uint32_t sprite_mask_row_bytes(Sprite::Pixel width)
{
    return ((uint32_t(width) + 31u) >> 5) * 4u;
}

static uint32_t sprite_packed_row_bytes(Sprite::Pixel width, uint32_t bitsPerPixel)
{
    return (uint32_t(width) * bitsPerPixel + 7u) >> 3;
}

static int32_t sprite_scaled_extent(Sprite::Pixels pixels,
                                    int32_t multiplier,
                                    int32_t divisor,
                                    uint32_t eigFactor)
{
    int64_t value = (int64_t)pixels * multiplier * (1 << eigFactor);
    if (divisor != 0)
        value /= divisor;
    return (int32_t)value;
}

static void sprite_store_rgb(uint32_t bbggrr00, uint8_t* out)
{
    out[0] = (uint8_t)((bbggrr00 >> 8) & 0xFFu);
    out[1] = (uint8_t)((bbggrr00 >> 16) & 0xFFu);
    out[2] = (uint8_t)((bbggrr00 >> 24) & 0xFFu);
}

static uint32_t sprite_lookup_rgb(const JobWS& job,
                                  uint32_t pixval,
                                  const ColourMapping& mapping);

static uint32_t sprite_modeword_bpp(Sprite::Type type)
{
    switch (type) {
        case Sprite::Type_Bpp1:      return 1;
        case Sprite::Type_Bpp2:      return 2;
        case Sprite::Type_Bpp4:      return 4;
        case Sprite::Type_Bpp8:      return 8;
        case Sprite::Type_Bpp16:
        case Sprite::Type_Bpp16_565: return 16;
        case Sprite::Type_Bpp32:     return 32;
        case Sprite::Type_Packed24:  return 24;
        default:                     return 0;
    }
}

class SpritePDFImageBuilder
{
public:
    SpritePDFImageBuilder(const Sprite::ResolvedSelector& sprite,
                          const Sprite::Info& spriteInfo,
                          const Sprite::PixelRect& sourceRect,
                          const ColourMapping& mapping,
                          bool useMask,
                          JobWS& job)
        : m_spriteInfo(spriteInfo)
        , m_sourceRect(sourceRect)
        , m_mapping(mapping)
        , m_useMask(useMask)
        , m_job(job)
        , m_hdr(sprite.header())
        , m_spritePalette()
        , m_log2bpp(0)
        , m_bitsPerPixel(0)
        , m_modeFlags(0)
        , m_nColour(0)
        , m_type(Sprite::Type_Old)
    {
    }

    MyError init();
    MyError registerColourImage(PDF::ImageRecord*& imageRecord);
    MyError registerMaskImage(PDF::ImageRecord*& imageRecord);

private:
    typedef uint32_t (*Map16Fn)(uint32_t, int);

    Sprite::Pixel width() const { return m_sourceRect.width(); }
    Sprite::Pixel height() const { return m_sourceRect.height(); }
    bool isPaletted() const { return m_bitsPerPixel <= 8; }
    bool hasAlpha() const {
        return m_bitsPerPixel == 32 &&
               (m_modeFlags & ModeFlag_DataFormatSub_Alpha) != 0u;
    }
    bool hasSpritePalette() const { return !m_spritePalette.isEmpty(); }

    const uint8_t* imageRow(Sprite::Pixel y) const {
        uint32_t row = m_hdr.height() - 1u - uint32_t(y);
        return m_hdr.imagePtr() + row * m_hdr.rowBytes();
    }

    const uint8_t* maskRow(Sprite::Pixel y) const {
        uint32_t row = m_hdr.height() - 1u - uint32_t(y);
        return m_hdr.maskPtr() + row * sprite_mask_row_bytes((Sprite::Pixel)m_spriteInfo.width());
    }

    uint32_t readPalettedPixel(Point<Sprite::Pixel> point) const;
    uint32_t read16Pixel(Point<Sprite::Pixel> point) const;
    uint32_t read24Pixel(Point<Sprite::Pixel> point) const;
    uint32_t read32Pixel(Point<Sprite::Pixel> point, uint8_t* alpha) const;
    bool readMaskPixel(Point<Sprite::Pixel> point) const;

    uint32_t lookupRGB(uint32_t pixval) const;
    Map16Fn map16Fn() const;
    MyError buildIndexed(uint8_t*& data, uint32_t& length,
                         uint8_t*& palette, uint32_t& paletteLength);
    MyError buildRGB(uint8_t*& data, uint32_t& length);
    MyError buildMask(uint8_t*& data, uint32_t& length);
    MyError buildSoftMask(uint8_t*& data, uint32_t& length);

private:
    const Sprite::Info&             m_spriteInfo;
    const Sprite::PixelRect&        m_sourceRect;
    const ColourMapping&            m_mapping;
    bool                            m_useMask;
    JobWS&                          m_job;
    const Sprite::HeaderView        m_hdr;
    Sprite::Palette                 m_spritePalette;
    uint32_t                        m_log2bpp;
    uint32_t                        m_bitsPerPixel;
    uint32_t                        m_modeFlags;
    uint32_t                        m_nColour;
    Sprite::Type                    m_type;
};

MyError SpritePDFImageBuilder::init()
{
    MyError err;
    if ((err = OS::xreadModeVariable(m_hdr.mode(),
                                     OS::ModeVar_Log2BPP,
                                     m_log2bpp)) != nullptr)
    {
        return err;
    }
    if ((err = OS::xreadModeVariable(m_hdr.mode(),
                                     OS::ModeVar_ModeFlags,
                                     m_modeFlags)) != nullptr)
    {
        return err;
    }
    if ((err = OS::xreadModeVariable(m_hdr.mode(),
                                     OS::ModeVar_NColour,
                                     m_nColour)) != nullptr)
    {
        return err;
    }

    m_type = Sprite::ModeWord(m_hdr.mode()).isModeNumber()
           ? Sprite::Type_Old
           : Sprite::ModeWord(m_hdr.mode()).type();

    m_bitsPerPixel = sprite_modeword_bpp(m_type);
    if (m_bitsPerPixel == 0) {
        if (m_log2bpp <= 5u)
            m_bitsPerPixel = 1u << m_log2bpp;
        else if (m_log2bpp == 6u)
            m_bitsPerPixel = 24;
    }

    if (isPaletted() && m_hdr.hasPalette()) {
        Sprite::Palette palette = m_hdr.palette();
        if (palette.size() >= (1u << m_bitsPerPixel))
            m_spritePalette = palette;
    }

    return nullptr;
}

uint32_t SpritePDFImageBuilder::lookupRGB(uint32_t pixval) const
{
    if (m_mapping.kind == ColourMapping::None &&
        hasSpritePalette() &&
        pixval < m_spritePalette.size())
    {
        return m_spritePalette[pixval].on;
    }

    return sprite_lookup_rgb(m_job, pixval, m_mapping);
}

SpritePDFImageBuilder::Map16Fn SpritePDFImageBuilder::map16Fn() const
{
    uint32_t colours = m_nColour + 1u;
    if (colours == 65536u && !!(m_modeFlags & ModeFlag_FullPalette))
        colours >>= 1;

    if (colours < 32768u)
        return sprite_map444;
    if (colours == 32768u)
        return sprite_map555;
    return sprite_map565;
}

uint32_t SpritePDFImageBuilder::readPalettedPixel(Point<Sprite::Pixel> point) const
{
    uint32_t bitIndex = uint32_t(point.x) * m_bitsPerPixel;
    const uint32_t* wordPtr =
        (const uint32_t*)(imageRow(point.y) + ((bitIndex >> 5) << 2));
    uint32_t word = *wordPtr;
    if ((bitIndex & 31u) != 0u)
        word = sprite_ror(word, bitIndex & 31u);

    return word & ((1u << m_bitsPerPixel) - 1u);
}

uint32_t SpritePDFImageBuilder::read16Pixel(Point<Sprite::Pixel> point) const
{
    const uint8_t* ptr = imageRow(point.y) + (uint32_t(point.x) << 1);
    ptr = (const uint8_t*)((uintptr_t)ptr & ~3u);
    uint32_t word = *(const uint32_t*)ptr;
    if ((uint32_t(point.x) & 1u) != 0u)
        word >>= 16;

    int rgb = (m_modeFlags & ModeFlag_DataFormatSub_RGB) != 0u;
    return map16Fn()(word & 0xffffu, rgb);
}

uint32_t SpritePDFImageBuilder::read24Pixel(Point<Sprite::Pixel> point) const
{
    const uint8_t* ptr = imageRow(point.y) + uint32_t(point.x) * 3u;
    if ((m_modeFlags & ModeFlag_DataFormatSub_RGB) != 0u)
        return (uint32_t(ptr[2]) << 16) | (uint32_t(ptr[1]) << 8) | ptr[0];

    return (uint32_t(ptr[0]) << 16) | (uint32_t(ptr[1]) << 8) | ptr[2];
}

uint32_t SpritePDFImageBuilder::read32Pixel(Point<Sprite::Pixel> point,
                                            uint8_t* alpha) const
{
    const uint8_t* ptr = imageRow(point.y) + (uint32_t(point.x) << 2);
    uint32_t pixel = *(const uint32_t*)ptr;

    if (alpha != nullptr)
        *alpha = (uint8_t)((pixel >> 24) & 0xffu);

    if ((m_modeFlags & ModeFlag_DataFormatSub_RGB) != 0u) {
        uint32_t lr = pixel << 8;
        pixel &= 0x0000FF00u;
        pixel |= sprite_ror(lr, 24u);
    }

    return pixel;
}

bool SpritePDFImageBuilder::readMaskPixel(Point<Sprite::Pixel> point) const
{
    const uint8_t* row = maskRow(point.y);
    const uint32_t* wordPtr = (const uint32_t*)(row + ((uint32_t(point.x) >> 5) << 2));
    uint32_t word = *wordPtr;
    word >>= (uint32_t(point.x) & 31u);
    return (word & 1u) != 0u;
}

MyError SpritePDFImageBuilder::buildIndexed(uint8_t*& data, uint32_t& length,
                                            uint8_t*& palette, uint32_t& paletteLength)
{
    uint32_t entries = 1u << m_bitsPerPixel;
    paletteLength = entries * 3u;
    palette = new uint8_t[paletteLength];
    if (palette == nullptr)
        return MyError::OOM();

    for (uint32_t i = 0; i < entries; ++i)
        sprite_store_rgb(lookupRGB(i), palette + i * 3u);

    uint32_t rowBytes = sprite_packed_row_bytes(width(), m_bitsPerPixel);
    length = rowBytes * uint32_t(height());
    data = new uint8_t[length];
    if (data == nullptr)
        return MyError::OOM();

    uint8_t* out = data;
    for (Sprite::Pixel y = 0; y < height(); ++y) {
        uint8_t outByte = 0;
        uint32_t outBits = 0;

        for (Sprite::Pixel x = 0; x < width(); ++x) {
            Point<Sprite::Pixel> point(m_sourceRect.x0 + x, m_sourceRect.y0 + y);
            uint32_t pixval = readPalettedPixel(point);
            outByte |= (uint8_t)(pixval << (8u - m_bitsPerPixel - outBits));
            outBits += m_bitsPerPixel;
            if (outBits == 8u) {
                *out++ = outByte;
                outByte = 0;
                outBits = 0;
            }
        }

        if (outBits != 0u)
            *out++ = outByte;
    }

    return nullptr;
}

MyError SpritePDFImageBuilder::buildRGB(uint8_t*& data, uint32_t& length)
{
    length = uint32_t(width()) * uint32_t(height()) * 3u;
    data = new uint8_t[length];
    if (data == nullptr)
        return MyError::OOM();

    uint8_t* out = data;
    for (Sprite::Pixel y = 0; y < height(); ++y) {
        for (Sprite::Pixel x = 0; x < width(); ++x) {
            Point<Sprite::Pixel> point(m_sourceRect.x0 + x, m_sourceRect.y0 + y);
            uint32_t rgb;
            if (m_bitsPerPixel <= 8)
                rgb = lookupRGB(readPalettedPixel(point));
            else if (m_bitsPerPixel == 16)
                rgb = read16Pixel(point);
            else if (m_bitsPerPixel == 24)
                rgb = read24Pixel(point);
            else
                rgb = read32Pixel(point, nullptr);

            out[0] = (uint8_t)(rgb & 0xffu);
            out[1] = (uint8_t)((rgb >> 8) & 0xffu);
            out[2] = (uint8_t)((rgb >> 16) & 0xffu);
            out += 3;
        }
    }

    return nullptr;
}

MyError SpritePDFImageBuilder::buildMask(uint8_t*& data, uint32_t& length)
{
    uint32_t rowBytes = sprite_packed_row_bytes(width(), 1);
    length = rowBytes * uint32_t(height());
    data = new uint8_t[length];
    if (data == nullptr)
        return MyError::OOM();

    uint8_t* out = data;
    for (Sprite::Pixel y = 0; y < height(); ++y) {
        uint8_t outByte = 0;
        uint32_t outBits = 0;

        for (Sprite::Pixel x = 0; x < width(); ++x) {
            Point<Sprite::Pixel> point(m_sourceRect.x0 + x, m_sourceRect.y0 + y);
            if (readMaskPixel(point))
                outByte |= (uint8_t)(0x80u >> outBits);

            outBits++;
            if (outBits == 8u) {
                *out++ = outByte;
                outByte = 0;
                outBits = 0;
            }
        }

        if (outBits != 0u)
            *out++ = outByte;
    }

    return nullptr;
}

MyError SpritePDFImageBuilder::buildSoftMask(uint8_t*& data, uint32_t& length)
{
    length = uint32_t(width()) * uint32_t(height());
    data = new uint8_t[length];
    if (data == nullptr)
        return MyError::OOM();

    uint8_t* out = data;
    for (Sprite::Pixel y = 0; y < height(); ++y) {
        for (Sprite::Pixel x = 0; x < width(); ++x) {
            Point<Sprite::Pixel> point(m_sourceRect.x0 + x, m_sourceRect.y0 + y);
            uint8_t alpha = 255;
            read32Pixel(point, &alpha);
            *out++ = alpha;
        }
    }

    return nullptr;
}

MyError SpritePDFImageBuilder::registerMaskImage(PDF::ImageRecord*& imageRecord)
{
    imageRecord = nullptr;

    if (width() <= 0 || height() <= 0)
        return nullptr;

    uint8_t* data = nullptr;
    uint32_t length = 0;
    MyError err = buildMask(data, length);
    if (err != nullptr) {
        delete[] data;
        return err;
    }

    imageRecord = m_job.m_pdfDocument.registerImage(uint32_t(width()),
                                                    uint32_t(height()),
                                                    PDF::ImageColourSpace_Gray,
                                                    1,
                                                    data,
                                                    length,
                                                    nullptr,
                                                    0,
                                                    true);
    delete[] data;
    if (imageRecord == nullptr)
        return MyError::OOM();
    return nullptr;
}

MyError SpritePDFImageBuilder::registerColourImage(PDF::ImageRecord*& imageRecord)
{
    imageRecord = nullptr;

    PDF::ImageRecord* maskRecord = nullptr;
    if (m_useMask && m_hdr.maskPtr() != nullptr) {
        MyError err = registerMaskImage(maskRecord);
        if (err != nullptr)
            return err;
    }

    PDF::ImageRecord* softMaskRecord = nullptr;
    if (hasAlpha()) {
        uint8_t* softMask = nullptr;
        uint32_t softMaskLength = 0;
        MyError err = buildSoftMask(softMask, softMaskLength);
        if (err != nullptr) {
            delete[] softMask;
            return err;
        }

        softMaskRecord = m_job.m_pdfDocument.registerImage(uint32_t(width()),
                                                           uint32_t(height()),
                                                           PDF::ImageColourSpace_Gray,
                                                           8,
                                                           softMask,
                                                           softMaskLength);
        delete[] softMask;
        if (softMaskRecord == nullptr)
            return MyError::OOM();
    }

    uint8_t* data = nullptr;
    uint32_t length = 0;
    uint8_t* palette = nullptr;
    uint32_t paletteLength = 0;
    PDF::ImageColourSpace colourSpace = PDF::ImageColourSpace_Rgb;
    uint32_t bitsPerComponent = 8;

    MyError err;
    if (isPaletted()) {
        colourSpace = PDF::ImageColourSpace_Indexed;
        bitsPerComponent = m_bitsPerPixel;
        err = buildIndexed(data, length, palette, paletteLength);
    } else {
        err = buildRGB(data, length);
    }
    if (err != nullptr) {
        delete[] data;
        delete[] palette;
        return err;
    }

    PDF::ObjectId maskObject;
    if (maskRecord != nullptr)
        maskObject = maskRecord->objectId();

    PDF::ObjectId softMaskObject;
    if (softMaskRecord != nullptr)
        softMaskObject = softMaskRecord->objectId();

    imageRecord = m_job.m_pdfDocument.registerImage(uint32_t(width()),
                                                    uint32_t(height()),
                                                    colourSpace,
                                                    bitsPerComponent,
                                                    data,
                                                    length,
                                                    palette,
                                                    paletteLength,
                                                    false,
                                                    maskObject,
                                                    softMaskObject);
    delete[] data;
    delete[] palette;
    if (imageRecord == nullptr)
        return MyError::OOM();
    return nullptr;
}

static uint32_t sprite_lookup_rgb(const JobWS& job,
                                  uint32_t pixval,
                                  const ColourMapping& mapping)
{
    switch (mapping.kind) {
        case ColourMapping::None:
            return pixval_lookup(pixval);

        case ColourMapping::Palette:
            return mapping.palette[pixval].on;

        case ColourMapping::GeneratedGreyTable: {
            // SpriteOp has already plotted through the generated 32K table into
            // an 8bpp temporary sprite, so the pixel value is itself a grey.
            uint32_t grey = pixval & 0xFFu;
            return (grey << 16) | (grey << 8) | grey;
        }

        case ColourMapping::ColourTrans: {
            uint8_t value = mapping.byteTable()[pixval];

            if (job.info.isColour()) {
                const ColourJob& colourJob(toColourJob(job));
                return colourJob.lookupPixelValue(value);
            }

            return (uint32_t(value) << 24) |
                   (uint32_t(value) << 16) |
                   (uint32_t(value) << 8);
        }
    }

    return pixval_lookup(pixval);
}

MyError sprite_mask_commonoutput(const Sprite::Selector& spriteIn,
                                 const Sprite::Info& spriteInfo,
                                 const Geometry::Size<uint32_t>& clip,
                                 JobWS& job)
{
    Output& output(job.output());

    if (!spriteInfo.hasMask())
        return output.str("0 0 1 1 re\nf\n");

    MyError err;
    Sprite::ResolvedSelector sprite;
    if ((err = spriteIn.resolve(sprite)) != nullptr)
        return err;

    const Sprite::HeaderView hdr = sprite.header();
    if (hdr.maskPtr() == nullptr)
        return output.str("0 0 1 1 re\nf\n");

    Sprite::PixelRect sourceRect(job.sourceclip_x,
                                 job.sourceclip_y,
                                 job.sourceclip_x + (Sprite::Pixel)clip.width,
                                 job.sourceclip_y + (Sprite::Pixel)clip.height);
    ColourMapping maskMapping(nullptr);
    SpritePDFImageBuilder builder(sprite, spriteInfo, sourceRect,
                                  maskMapping, false, job);
    if ((err = builder.init()) != nullptr)
        return err;

    PDF::ImageRecord* imageRecord;
    if ((err = builder.registerMaskImage(imageRecord)) != nullptr)
        return err;

    return sprite_do_image(*imageRecord, output);
}


MyError sprite_commonoutput(const Sprite::Selector& spriteIn,
                            const Sprite::Info& spriteInfo,
                            const Geometry::Size<uint32_t>& clip,
                            const ColourMapping& mapping,
                            bool useMask,
                            uint32_t log2bpc,
                            JobWS& job)
{
    MyError err;
    (void)log2bpc;

    Sprite::ResolvedSelector sprite;
    if ((err = spriteIn.resolve(sprite)) != nullptr)
        return err;

    Sprite::PixelRect sourceRect(job.sourceclip_x,
                                 job.sourceclip_y,
                                 job.sourceclip_x + (Sprite::Pixel)clip.width,
                                 job.sourceclip_y + (Sprite::Pixel)clip.height);
    SpritePDFImageBuilder builder(sprite, spriteInfo, sourceRect,
                                  mapping, useMask, job);
    if ((err = builder.init()) != nullptr)
        return err;

    PDF::ImageRecord* imageRecord;
    if ((err = builder.registerColourImage(imageRecord)) != nullptr)
        return err;

    return sprite_do_image(*imageRecord, job.output());
}

MyError sprite_put(const Sprite::Selector& sprite,
                   const Point<OS::Unit>& point,
                   Sprite::PlotAction plotAction,
                   const Sprite::ScaleFactor *scale,
                   const ColourTrans::Table* table,
                   JobWS& job)
{
    MyError err;
    CoreWS& ws = CoreWS::instance();

    Output& output(job.output());
    bool useMask = !!(plotAction & Sprite::PlotAction_UseMask);
    const Sprite::ScaleFactor *scale_factors = nullptr;
    Sprite::Info spriteInfo;

    ColourMapping mapping(table);

    job.sourceclip_x = 0;
    job.sourceclip_y = 0;

    ScopedPassthrough passthrough(ws.interceptMgr(), Passthrough_Sprite);
    (void)passthrough;

#if PSCoordSpeedUps
    if ((err = ensure_OScoords(output, job)) != nullptr)
        goto sprite_put_cleanup;
#endif

    if ((err = output_gsave(job)) != nullptr)
        goto sprite_put_cleanup;

    if ((err = sprite_translateby(point.x.raw(), point.y.raw(), output)) != nullptr)
        goto sprite_put_cleanup;

    scale_factors = scale;

    // Check whether the user has asked to use the sprite's palette, rather
    // than the translation table.  Adjust if so.
    // https://www.riscosopen.org/wiki/documentation/show/OS_SpriteOp%20Scaled%2FTransformed%20Plot%20Flags
    if ((err = sprite_checkR5bit4(sprite, plotAction, mapping)) != nullptr)
        goto sprite_put_cleanup;

    if ((err = spriteInfo.get(sprite)) != nullptr)
        goto sprite_put_cleanup;

    if (spriteInfo.width() == 0 || spriteInfo.height() == 0) {
        err = output_grestore(job);
        goto sprite_put_cleanup;
    }

    if (!spriteInfo.hasMask())
        useMask = false;

    if ((plotAction & Sprite::PlotAction_GCOLMask) != OS::GCOLAction_Src) {
        err = output_grestore(job);
        goto sprite_put_cleanup;
    }

#if Medusa
    uint32_t log2bpp;
    if ((err = OS::xreadModeVariable(spriteInfo.mode(), OS::ModeVar_Log2BPP, log2bpp)) != nullptr)
        goto sprite_put_cleanup;

    if (log2bpp == 4 || log2bpp == 5) {
        // If output is destined for a monochrome printer, fudge the sprite mode.
        if (!job.info.isColour()) {
            Sprite::ModeWord modeWord(spriteInfo.mode());
    
            if ((err = mapping.makeTable(modeWord)) != nullptr)
                goto sprite_put_cleanup;

            // Given the sprite is 16bpp or 32bpp, the spriteMode must be a 
            // RO3.5 or RO5 format ModeWord.
    
            // Massage the sprite mode word into a new RO3.5 ModeWord that
            // has a similar DPI, but which is 8bpp for greyscaling purposes.
            Sprite::ModeWord greyMode = medusa_same_dpi_g256_mode(modeWord);

            spriteInfo.setMode(greyMode);
        }
    }
#endif

    {
        int32_t scale_x = 1;
        int32_t scale_y = 1;
        int32_t scale_x_div = 1;
        int32_t scale_y_div = 1;
        if (scale_factors != nullptr &&
            scale_factors != (const Sprite::ScaleFactor *)-1)
        {
            scale_x = (int32_t)scale_factors->multiplierX;
            scale_y = (int32_t)scale_factors->multiplierY;
            scale_x_div = (int32_t)scale_factors->divisorX;
            scale_y_div = (int32_t)scale_factors->divisorY;
        }

        int32_t draw_w = sprite_scaled_extent((Sprite::Pixels)spriteInfo.width(),
                                              scale_x,
                                              scale_x_div,
                                              job.screenVars.currxeig);
        int32_t draw_h = sprite_scaled_extent((Sprite::Pixels)spriteInfo.height(),
                                              scale_y,
                                              scale_y_div,
                                              job.screenVars.curryeig);

        if ((err = output.numSpace(draw_w)) != nullptr)
            goto sprite_put_cleanup;
        if ((err = output.numSpace(0)) != nullptr)
            goto sprite_put_cleanup;
        if ((err = output.numSpace(0)) != nullptr)
            goto sprite_put_cleanup;
        if ((err = output.numSpace(-draw_h)) != nullptr)
            goto sprite_put_cleanup;
        if ((err = output.numSpace(0)) != nullptr)
            goto sprite_put_cleanup;
        if ((err = output.numSpace(draw_h)) != nullptr)
            goto sprite_put_cleanup;
        if ((err = output.str("cm\n")) != nullptr)
            goto sprite_put_cleanup;
    }

    if ((err = sprite_commonoutput(sprite, spriteInfo, spriteInfo.size(),
                                   mapping, useMask, 0,
                                   job)) != nullptr)
    {
        goto sprite_put_cleanup;
    }

    err = output_grestore(job);

sprite_put_cleanup:
#if Medusa
    // colourTrans32K should be auto-destroyed.
#endif

    return err;
}

static MyError sprite_mask(const Sprite::Selector& sprite,
                           const Point<OS::Unit>& point,
                           Sprite::PlotAction gcolAction,
                           const Sprite::ScaleFactor *scale,
                           const void *trans_table,
                           JobWS& job)
{
    MyError err;
    CoreWS& ws = CoreWS::instance();

    Output& output(job.output());

    Sprite::Info spriteInfo;

    job.sourceclip_x = 0;
    job.sourceclip_y = 0;

    ScopedPassthrough passthrough(ws.interceptMgr(), Passthrough_Sprite);
    (void)passthrough;
    (void)gcolAction;
    (void)trans_table;

#if PSCoordSpeedUps
    if ((err = ensure_OScoords(output, job)) != nullptr)
        goto sprite_mask_cleanup;
    if ((err = colour_ensure(job)) != nullptr)
        goto sprite_mask_cleanup;
#endif
    if ((err = output_gsave(job)) != nullptr)
        goto sprite_mask_cleanup;

    if ((err = sprite_translateby(point.x.raw(), point.y.raw(), output)) != nullptr)
        goto sprite_mask_cleanup;

    if ((err = spriteInfo.get(sprite)) != nullptr)
        goto sprite_mask_cleanup;

    if (spriteInfo.width() == 0 || spriteInfo.height() == 0) {
        err = output_grestore(job);
        goto sprite_mask_cleanup;
    }

    {
        int32_t scale_x = 1;
        int32_t scale_y = 1;
        int32_t scale_x_div = 1;
        int32_t scale_y_div = 1;
        if (scale != nullptr &&
            scale != (const Sprite::ScaleFactor *)-1)
        {
            scale_x = (int32_t)scale->multiplierX;
            scale_y = (int32_t)scale->multiplierY;
            scale_x_div = (int32_t)scale->divisorX;
            scale_y_div = (int32_t)scale->divisorY;
        }

        int32_t draw_w = sprite_scaled_extent((Sprite::Pixels)spriteInfo.width(),
                                              scale_x,
                                              scale_x_div,
                                              job.screenVars.currxeig);
        int32_t draw_h = sprite_scaled_extent((Sprite::Pixels)spriteInfo.height(),
                                              scale_y,
                                              scale_y_div,
                                              job.screenVars.curryeig);

        if ((err = output.numSpace(draw_w)) != nullptr)
            goto sprite_mask_cleanup;
        if ((err = output.numSpace(0)) != nullptr)
            goto sprite_mask_cleanup;
        if ((err = output.numSpace(0)) != nullptr)
            goto sprite_mask_cleanup;
        if ((err = output.numSpace(-draw_h)) != nullptr)
            goto sprite_mask_cleanup;
        if ((err = output.numSpace(0)) != nullptr)
            goto sprite_mask_cleanup;
        if ((err = output.numSpace(draw_h)) != nullptr)
            goto sprite_mask_cleanup;
        if ((err = output.str("cm\n")) != nullptr)
            goto sprite_mask_cleanup;
    }

    if ((err = sprite_mask_commonoutput(sprite, spriteInfo, spriteInfo.size(), job)) != nullptr)
        goto sprite_mask_cleanup;

    err = output_grestore(job);

sprite_mask_cleanup:
    return err;
}

MyError sprite_put(SpritePlotBlock& block,
                   const Point<OS::Unit>& point,
                   const Sprite::ScaleFactor* scale,
                   CoreJobWS& coreJob)
{
    return sprite_put(block.sprite, point, block.plotAction,
                      scale, block.colTable, toJobWS(coreJob));
}

MyError sprite_mask(SpritePlotBlock& block,
                    const Point<OS::Unit>& point,
                    const Sprite::ScaleFactor* scale,
                    CoreJobWS& coreJob)
{
    return sprite_mask(block.sprite, point,
                       Sprite::PlotAction(OS::GCOLAction_Src),
                       scale, nullptr, toJobWS(coreJob));
}
