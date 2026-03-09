#ifndef PDRIVERPS_JOBWS_H
#define PDRIVERPS_JOBWS_H

#include <stdint.h>

#include "PDriverPS.h"
#include "Common/Ascii85.h"
#include "Core/Job.h"
#include "Common/Font.h"
#include "PDriverPS/PsDocument.h"

/* PDriverPS.JobWS -> C */

struct ColourJobWS;

struct JobWS : public CoreJobWS
{
public:
    JobWS(SharedOutputBuffer& sharedOutput)
        : m_document(false, false, false, false),
          m_sharedOutput(sharedOutput)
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
    PsDocument& document() { return m_document; }
    const PsDocument& document() const { return m_document; }

#if PSCoordSpeedUps
    uint32_t realcolour;
#endif

    /* Current colour stack. */
    uint32_t currentcolptr;
    uint32_t currentcols[7];

#if PSTextSpeedUps
    FontHandle *currentfontptr;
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

#if PSCoordSpeedUps
    uint32_t coordsystem;
    int32_t coordscaleX;
    int32_t coordscaleY;
#endif

private:
    PsDocument          m_document;
    SharedOutputBuffer& m_sharedOutput;
};

struct ColourJobWS : public JobWS
{
    ColourJobWS(SharedOutputBuffer& sharedOutput)
        : JobWS(sharedOutput)
    {
    }

    uint32_t m_pixelValues[256];
};

inline JobWS& toJobWS(CoreJobWS& coreJobWS)
{
    return (JobWS&)coreJobWS;
}

inline const JobWS& toJobWS(const CoreJobWS& coreJobWS)
{
    return (const JobWS&)coreJobWS;
}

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
