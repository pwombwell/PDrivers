#include "Core/PDriver.h"
#include "Document.h"

#include "Core/UserRectangle.h"

namespace PS {

FontCatalogue::~FontCatalogue()
{
    DeclaredFont* font;

    while ((font = m_declaredFonts.detachHead()) != nullptr)
        delete font;
}

Document::Document(Flag flags)
    : m_currentRect(nullptr)
    , m_flags(Flag(flags | Flag_SendPrologue))
{
    resetBoundingBox();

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

void Document::includeBoundingBox(const Rect<Unit>& bounds)
{
    if (m_boundingBox.isEmpty())
        m_boundingBox = bounds;
    else
        m_boundingBox.unionWith(bounds);
}

Rect<Unit> Document::boundingBoxOrEmpty() const
{
    if (m_boundingBox.isEmpty())
        return Rect<Unit>(0, 0, 0, 0);

    return m_boundingBox;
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
