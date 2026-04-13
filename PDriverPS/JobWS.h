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

struct Context {
    uint32_t colour;

#if PSTextSpeedUps
    FontHandle font;
#endif
};

struct ContextStack {
    ContextStack() : m_current(&m_contexts[0]) {
        // Current colour & font are unknown.
        m_contexts[0].colour = 0xFFFFFFFFu;
#if PSTextSpeedUps
        m_contexts[0].font = 0xFFFFFFFFu;
#endif
    }

    FontHandle currentFont() { return m_current->font; }
    uint32_t currentColour() { return m_current->colour; }

    Context& current() { return *m_current; }

    void push() {
        // Duplicate last entry - modified later if necessary.
        Context* current = m_current;
        m_current++;
        *m_current = *current;

#if DevelopmentChecks
        if (current - &m_contexts[0] >= sizeof(m_contexts) / sizeof (Context))
            return &saveoverflowdisaster;
#endif
    }

    void pop() {
        m_current--;

#if DevelopmentChecks
        if (m_current < &m_contexts[0]) return &restoreunderflowdisaster;
#endif
    }

    void invalidate(FontHandle font) {
#if PSTextSpeedUps
        for (Context* ctx = &m_contexts[0]; ctx <= m_current; ctx++) {
            if (ctx->font == font)
                ctx->font = 0xffffffffu;
        }
#endif
    }

private:
    Context* m_current;
    Context  m_contexts[7];
};

struct JobWS : public CoreJobWS
{
public:
    JobWS()
        : m_document(false, false, false, false)
    {
    }

    bool hasPixelValuesTable() const
    {
        return (info.features & PDriverInfo::Colour_Colour) != 0;
    }

    uint32_t* getPixelValuesTable() const;

public:
    PsDocument& document() { return m_document; }
    const PsDocument& document() const { return m_document; }

    FontColourContext& fontColours() { return m_fontColours; }
    const FontColourContext& fontColours() const { return m_fontColours; }

#if PSCoordSpeedUps
    uint32_t realcolour;
#endif

    ContextStack m_context;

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
    PsDocument          m_document;
    FontColourContext   m_fontColours;
};

struct ColourJobWS : public JobWS
{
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
