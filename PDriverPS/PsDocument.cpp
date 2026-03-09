#include "Core/PDriver.h"
#include "PsDocument.h"

#include "Core/UserRectangle.h"

#include <string.h>

PsFontCatalog::PsFontCatalog()
{
    m_hasDeclaredFonts = false;
    m_declaredFonts.init();
    clearMappings();
}

_kernel_oserror* PsFontCatalog::freeDynamicStorage()
{
    return m_declaredFonts.empty();
}

void PsFontCatalog::clearMappings()
{
    memset(m_fontMapping, 0, sizeof(m_fontMapping));
}

PsDocument::PsDocument(bool useCtrlD,
                       bool verbose,
                       bool accents,
                       bool level2)
{
    m_currentRect = nullptr;

    resetBoundingBox();

    m_flags = 0;
    setFlag(Flag_UseCtrlD, useCtrlD);
    setFlag(Flag_Verbose, verbose);
    setFlag(Flag_Accents, accents);
    setFlag(Flag_Level2, level2);
    setFlag(Flag_SendPrologue, true);

    clearSourceClip();
}

UserRectangle* PsDocument::takeCurrentRect()
{
    UserRectangle* rect = m_currentRect;
    if (rect != nullptr)
        m_currentRect = rect->next();

    return rect;
}

void PsDocument::resetBoundingBox()
{
    m_jobBoundingBox[0] = 0x7fffffff;
    m_jobBoundingBox[1] = 0x7fffffff;
    m_jobBoundingBox[2] = (int32_t)0x80000000u;
    m_jobBoundingBox[3] = (int32_t)0x80000000u;
}

void PsDocument::includeBoundingBox(int32_t left, int32_t bottom, int32_t right, int32_t top)
{
    if (m_jobBoundingBox[0] > left)
        m_jobBoundingBox[0] = left;
    if (m_jobBoundingBox[1] > bottom)
        m_jobBoundingBox[1] = bottom;
    if (m_jobBoundingBox[2] < right)
        m_jobBoundingBox[2] = right;
    if (m_jobBoundingBox[3] < top)
        m_jobBoundingBox[3] = top;
}

void PsDocument::boundingBoxOrEmpty(int32_t& left, int32_t& bottom, int32_t& right, int32_t& top) const
{
    left = m_jobBoundingBox[0];
    bottom = m_jobBoundingBox[1];
    right = m_jobBoundingBox[2];
    top = m_jobBoundingBox[3];

    if (left > right) {
        left = 0;
        bottom = 0;
        right = 0;
        top = 0;
    }
}

void PsDocument::setSourceClip(int32_t x, int32_t y)
{
    m_sourceClipX = x;
    m_sourceClipY = y;
}

void PsDocument::clearSourceClip()
{
    m_sourceClipX = 0;
    m_sourceClipY = 0;
}
