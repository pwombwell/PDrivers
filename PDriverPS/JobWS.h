#ifndef PDRIVERPS_JOBWS_H
#define PDRIVERPS_JOBWS_H

#include <stdint.h>

#include "PDriverPS.h"
#include "Common/Ascii85.h"
#include "Common/ColTrans.h"
#include "Common/FontColours.h"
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

    FontColourContext& fontColours() { return m_fontColours; }
    const FontColourContext& fontColours() const { return m_fontColours; }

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

    /* Start position of current VDU 5 string. */
    Point<OS::Unit> startofvdu5str;

    /* VDU 5 chars defined table. */
    uint32_t vducharsdefined[7];

#if PSCoordSpeedUps
    uint32_t coordsystem;
    int32_t coordscaleX;
    int32_t coordscaleY;
#endif

#if Medusa
    ColourTransBlock32K m_colourTrans;
#endif

private:
    PsDocument          m_document;
    FontColourContext   m_fontColours;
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
