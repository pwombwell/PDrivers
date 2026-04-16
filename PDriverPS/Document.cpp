#include "Core/PDriver.h"
#include "Document.h"

#include "Core/UserRectangle.h"

namespace PS {

FontCatalogue::FontCatalogue()
{
    m_hasDeclaredFonts = false;
    m_declaredFonts.empty();
    clearMappings();
}

MyError FontCatalogue::freeDynamicStorage()
{
    m_declaredFonts.empty();
    return nullptr;
}

void FontCatalogue::clearMappings()
{
    m_fontMapping.clear();
}

Document::Document(bool useCtrlD,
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

const UserRectangle* Document::takeCurrentRect()
{
    const UserRectangle* rect = m_currentRect;
    if (rect != nullptr)
        m_currentRect = rect->next();

    return rect;
}

void Document::resetBoundingBox()
{
    m_boundingBox.setEmpty();
}

void Document::includeBoundingBox(const IntRect& bounds)
{
    if (m_boundingBox.isEmpty())
        m_boundingBox = bounds;
    else
        m_boundingBox.unionWith(bounds);
}

void Document::boundingBoxOrEmpty(int32_t& left, int32_t& bottom, int32_t& right, int32_t& top) const
{
    if (m_boundingBox.isEmpty()) {
        left = 0;
        bottom = 0;
        right = 0;
        top = 0;
        return;
    }

    left = m_boundingBox.x0;
    bottom = m_boundingBox.y0;
    right = m_boundingBox.x1;
    top = m_boundingBox.y1;
}

void Document::setSourceClip(int32_t x, int32_t y)
{
    m_sourceClipX = x;
    m_sourceClipY = y;
}

void Document::clearSourceClip()
{
    m_sourceClipX = 0;
    m_sourceClipY = 0;
}

} // namespace PS
