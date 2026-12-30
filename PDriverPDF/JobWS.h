#ifndef PDRIVERPDF_JOBWS_H
#define PDRIVERPDF_JOBWS_H

#include <stdint.h>

#include "PDriverPDF.h"
#include "GlobalWS.h"
#include "FontChunkPainter.h"
#include "Output.h"
#include "PDF/Document.h"
#include "PDF/Links.h"
#include "PDF/Outline.h"

#include "Common/Ascii85.h"
#include "Common/ColTrans.h"
#include "Common/ColourPixelValues.h"
#include "Common/GraphicsContext.h"
#include "Common/DeclaredFont.h"
#include "Common/PrinterFontName.h"
#include "Core/Job.h"

class ColourJob;

struct JobWS : public CoreJobWS
{
public:
    JobWS(FileHandle file, bool illustration, PDriverWS& ws);
    virtual ~JobWS(); // Norcroft warns if not explicitly virtual.

    MyError init(const char* title);
    virtual MyError addBookmark(uint32_t id, uint32_t rectangleId, uint32_t flags,
                                const Rect<OS::Unit>* box, const char* title,
                                uint32_t parentId, uint32_t order);
    virtual MyError addLink(uint32_t targetId, uint32_t rectangleId, uint32_t flags,
                            const Rect<OS::Unit>* box, const char* url);
    virtual MyError addLinkTarget(uint32_t id, uint32_t rectangleId, uint32_t flags,
                                  const Rect<OS::Unit>* box);

    PDFFontChunkPainter& chunkPainter() { return m_chunkPainter; }
    const PDFFontChunkPainter& chunkPainter() const { return m_chunkPainter; }

    FontHandleNameCache& fontHandleNameCache() { return m_fontHandleNameCache; }
    const FontHandleNameCache& fontHandleNameCache() const { return m_fontHandleNameCache; }

    void clearMappedFont(FontHandle handle) { m_fontHandleNameCache.forget(handle); }
    void clearMappedFonts() { m_fontHandleNameCache.clear(); }

    Output& output() { return m_output; }
    GraphicsContext& gc() { return m_gc; }

public:
    UserRectangle *currentrect;

#if PSCoordSpeedUps
    uint32_t realcolour;
#endif

    /* Start position of current VDU 5 string. */
    Point<OS::Unit> startofvdu5str;

    /* VDU 5 chars defined table. */
    uint32_t vducharsdefined[7];
    uint8_t vduchardata[256][8];

    /* Declared fonts list head. */
    Utils::List<DeclaredFont> declaredfonts;

    // Job flags.
    bool jobaccents;
    bool    jobclipped;
    uint8_t jobbaseclip;

    /* Source clipping offsets. */
    int32_t sourceclip_x;
    int32_t sourceclip_y;

    PDF::Document m_pdfDocument;
    PDF::Links    m_links;
    PDF::Outline  m_outline;

private:
    JobWS(const JobWS&) = delete;
    JobWS& operator=(const JobWS&) = delete;

private:
    Output              m_output;
    GraphicsContext     m_gc;
    FontHandleNameCache m_fontHandleNameCache;
    PDFFontChunkPainter m_chunkPainter;
};

class ColourJob : public JobWS
{
public:
    ColourJob(FileHandle file, bool illustration, PDriverWS& ws)
        : JobWS(file, illustration, ws)
    { }

    uint32_t lookupPixelValue(uint8_t value) const { return m_pixelValues.get(value); }
    uint8_t  rgbToPixelValue(uint32_t rgb) { return m_pixelValues.rgbToPixelValue(rgb); }

private:
    ColourJob(const ColourJob&) = delete;
    ColourJob& operator=(const ColourJob&) = delete;

private:
    ColourPixelValues m_pixelValues;
};



inline JobWS& toJobWS(CoreJobWS& coreJobWS)
{
    return (JobWS&)coreJobWS;
}

inline const JobWS& toJobWS(const CoreJobWS& coreJobWS)
{
    return (const JobWS&)coreJobWS;
}

// Norcroft says it's ambiguous if these take CoreJobWS...
inline ColourJob& toColourJob(JobWS& jobWS)
{
    return (ColourJob&)jobWS;
}

inline const ColourJob& toColourJob(const JobWS& jobWS)
{
    return (const ColourJob&)jobWS;
}

#endif
