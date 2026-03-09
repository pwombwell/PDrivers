#ifndef PDRIVERPDF_JOBWS_H
#define PDRIVERPDF_JOBWS_H

#include <stdint.h>

#include "PDriverPDF.h"

#include "Common/Ascii85.h"
#include "Common/Font.h"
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

public:
    UserRectangle *currentrect;

    /* Job level bounding box: left, bottom, right, top. */
    int32_t jobboundingbox[4];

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

    /* Current font colour settings. */
    uint32_t absfontcols;
    uint32_t bgfontrgb;
    uint32_t fgfontrgb;
    uint32_t bgfontgcol;
    uint32_t fgfontgcol;
    uint32_t fgfontoff;

    /* Checkpoint font colour settings. */
    uint32_t absfontcols2;
    uint32_t bgfontrgb2;
    uint32_t fgfontrgb2;
    uint32_t bgfontgcol2;
    uint32_t fgfontgcol2;
    uint32_t fgfontoff2;

    /* Start position of current VDU 5 string. */
    int32_t startofvdu5str[2];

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
    uint8_t jobclipped;
    uint8_t jobbaseclip;
    uint8_t joblevel2;
    uint8_t sendprologue;
    uint8_t _pad_flags[1];

    /* Source clipping offsets. */
    int32_t sourceclip_x;
    int32_t sourceclip_y;

    /* Font handle -> PostScript name mapping. */
    uint32_t fontmapping[256];

    /* ---- PDF output state ---- */
    PdfDocument m_pdfDocument;

private:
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
