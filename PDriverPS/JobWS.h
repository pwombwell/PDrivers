#ifndef PDRIVERPS_JOBWS_H
#define PDRIVERPS_JOBWS_H

#include <stdint.h>

#include "PDriverPS.h"
#include "Document.h"
#include "Output.h"

#include "Common/Ascii85.h"
#include "Common/ColTrans.h"
#include "Common/GraphicsContext.h"
#include "Common/Font.h"
#include "Common/FontColours.h"
#include "Core/Job.h"

/* PDriverPS.JobWS -> C */

class PDriverWS;
struct ColourJobWS;

struct JobWS : public CoreJobWS
{
public:
    JobWS(FileHandle file, bool illustration, CoreWS& ws)
        : CoreJobWS(file, illustration, ws)
        , m_output(file)
        , m_document(false, false, false, false)
    {
    }

    bool hasPixelValuesTable() const { return info.isColour(); }
    uint32_t* getPixelValuesTable() const;

    PS::Document& document() { return m_document; }
    const PS::Document& document() const { return m_document; }

    FontColourContext& fontColours() { return m_fontColours; }
    const FontColourContext& fontColours() const { return m_fontColours; }

    Output& output() { return m_output; }





public:
#if PSCoordSpeedUps
    uint32_t realcolour;
#endif

    GraphicsContextStack m_context;

    /* Start position of current VDU 5 string. */
    Point<OS::Unit> startofvdu5str;

    // Which VDU 5 character definitions have been sent to the PostScript
    // interpreter and are still up to date. Character C is in this state if and
    // only if bit (C MOD 32) is set in word (C DIV 32)-1 in the following array
    // of seven words, or equivalently if bit (C MOD 8) is set in byte
    // (C DIV 8)-4.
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
    Output              m_output;
    PS::Document        m_document;
    FontColourContext   m_fontColours;
};

struct ColourJobWS : public JobWS
{
    ColourJobWS(FileHandle file, bool illustration, CoreWS& ws)
        : JobWS(file, illustration, ws)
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
