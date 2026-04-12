#ifndef PDRIVERPDF_JOBWS_H
#define PDRIVERPDF_JOBWS_H

#include <stdint.h>

#include "PDriverPDF.h"

#include "Common/Ascii85.h"
#include "Common/ColTrans.h"
#include "Common/FontColours.h"
#include "Common/Font.h"
#include "Common/PrinterFontName.h"
#include "Core/Job.h"
#include "PDriverPDF/PdfDocument.h"

/* PDriverPDF.JobWS -> C */

struct ColourJobWS;

struct JobWS : public CoreJobWS
{
public:
    JobWS(SharedOutputBuffer& sharedOutput)
        : m_sharedOutput(sharedOutput)
    {
    }

    bool hasPixelValuesTable() const
    {
        return (info.features & PDriverInfo::Colour_Colour) != 0;
    }

    uint32_t* getPixelValuesTable() const;

    SharedOutputBuffer& sharedOutput() { return m_sharedOutput; }
    const SharedOutputBuffer& sharedOutput() const { return m_sharedOutput; }

    FontColourContext& fontColours() { return m_fontColours; }
    const FontColourContext& fontColours() const { return m_fontColours; }

    PrinterFontMapping& fontMapping() { return m_fontMapping; }
    const PrinterFontMapping& fontMapping() const { return m_fontMapping; }
    const char* mappedFont(FontHandle handle) const { return m_fontMapping.lookup(handle); }
    void setMappedFont(FontHandle handle, const char* psFontName) { m_fontMapping.remember(handle, psFontName); }
    void clearMappedFont(FontHandle handle) { m_fontMapping.forget(handle); }
    void clearMappedFonts() { m_fontMapping.clear(); }

public:
    UserRectangle *currentrect;

#if PSCoordSpeedUps
    uint32_t realcolour;
#endif

    /* Current colour stack. */
    uint32_t *currentcolptr;
    uint32_t currentcols[7];

#if PSTextSpeedUps
    FontHandle* currentfontptr;
    FontHandle currentfonts[7];
#endif

    /* Start position of current VDU 5 string. */
    Point<OS::Unit> startofvdu5str;

    /* VDU 5 chars defined table. */
    uint32_t vducharsdefined[7];
    uint8_t vduchardata[256][8];

#if PSCoordSpeedUps
    uint32_t coordsystem;
    int32_t coordscaleX;
    int32_t coordscaleY;
#endif

    /* Declared fonts list head. */
    DeclaredFontList declaredfonts;

    /* Job flags. */
    uint8_t jobusectrld;
    uint8_t jobverbose;
    uint8_t jobaccents;
    bool jobclipped;
    uint8_t jobbaseclip;
    uint8_t joblevel2;
    uint8_t sendprologue;

    /* Source clipping offsets. */
    int32_t sourceclip_x;
    int32_t sourceclip_y;

    PDF::Document m_pdfDocument;

#if Medusa
    ColourTransBlock32K m_colourTrans;
#endif

private:
    PrinterFontMapping   m_fontMapping;
    FontColourContext   m_fontColours;
    SharedOutputBuffer& m_sharedOutput;
};

inline JobWS& toJobWS(CoreJobWS& coreJobWS)
{
    return (JobWS&)coreJobWS;
}

inline const JobWS& toJobWS(const CoreJobWS& coreJobWS)
{
    return (const JobWS&)coreJobWS;
}

struct ColourJobWS : public JobWS
{
    ColourJobWS(SharedOutputBuffer& sharedOutput)
        : JobWS(sharedOutput)
    {
    }

    uint32_t m_pixelValues[256];
};

inline ColourJobWS& toColourJobWS(JobWS& jobWS)
{
    return (ColourJobWS&)jobWS;
}

inline const ColourJobWS& toColourJobWS(const JobWS& jobWS)
{
    return (const ColourJobWS&)jobWS;
}

inline uint32_t* JobWS::getPixelValuesTable() const
{
    return (uint32_t*)toColourJobWS(*this).m_pixelValues;
}

#endif
