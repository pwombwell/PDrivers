#ifndef PDRIVERPS_PSDOCUMENT_H
#define PDRIVERPS_PSDOCUMENT_H

#include "Core/PDriver.h"

#include "Types.h"

#include "Common/Font.h"
#include "Common/PrinterFontName.h"
#include "RLib/Geometry.h"
#include "RLibX/Utils/EnumBitmaskOps.h"

class UserRectangle;

using namespace riscos::Geometry;

namespace PS {

class FontCatalogue
{
public:
    FontCatalogue() : m_hasDeclaredFonts(false) {}
    ~FontCatalogue();

    DeclaredFontList& declaredFonts() { return m_declaredFonts; }
    const DeclaredFontList& declaredFonts() const { return m_declaredFonts; }

    DeclaredFont* firstDeclaredFont() const { return m_declaredFonts.head(); }
    bool hasDeclaredFonts() const { return m_hasDeclaredFonts; }
    bool hasDeclaredFontEntries() const { return m_declaredFonts.head() != nullptr; }

    void resetDeclaredFonts()
    {
        m_hasDeclaredFonts = true;
        DeclaredFont* font;
        while ((font = m_declaredFonts.detachHead()) != nullptr)
            delete font;
    }

    void addDeclaredFont(DeclaredFont* node)
    {
        m_hasDeclaredFonts = true;
        m_declaredFonts.addHead(node);
    }

    PrinterFontMapping& fontMapping() { return m_fontMapping; }
    const PrinterFontMapping& fontMapping() const { return m_fontMapping; }

    const char* mappedFont(FontHandle handle) const { return m_fontMapping.lookup(handle); }
    void setMappedFont(FontHandle handle, const char* psFontName) { m_fontMapping.remember(handle, psFontName); }
    void clearMappedFont(FontHandle handle) { m_fontMapping.forget(handle); }

private:
    DeclaredFontList m_declaredFonts;
    PrinterFontMapping m_fontMapping;
    bool             m_hasDeclaredFonts;
};

class Document
{
public:
    enum Flag {
        Flag_None           = 0,
        Flag_UseCtrlD       = 1u<<0,
        Flag_Verbose        = 1u<<1,
        Flag_Accents        = 1u<<2,
        Flag_Level2         = 1u<<3,
        Flag_Clipped        = 1u<<4,
        Flag_SendPrologue   = 1u<<5
    };

    Document(Flag flags);

    const UserRectangle* currentRect() const { return m_currentRect; }
    void setCurrentRect(const UserRectangle* rect) { m_currentRect = rect; }
    const UserRectangle* takeCurrentRect();

    void resetBoundingBox();
    void includeBoundingBox(const Rect<Unit>& bounds);
    Rect<Unit> boundingBoxOrEmpty() const;

    bool useCtrlD() const { return !!(unsigned(m_flags) & unsigned(Flag_UseCtrlD)); }
    bool verbose() const { return !!(unsigned(m_flags) & unsigned(Flag_Verbose)); }
    void setVerbose(bool verbose) { setFlag(Flag_Verbose, verbose); }
    bool accents() const { return !!(unsigned(m_flags) & unsigned(Flag_Accents)); }
    bool level2() const { return !!(unsigned(m_flags) & unsigned(Flag_Level2)); }

    bool shouldSendPrologue() const { return !!(unsigned(m_flags) & unsigned(Flag_SendPrologue)); }
    void markPrologueSent() { setFlag(Flag_SendPrologue, false); }

    bool clipped() const { return !!(unsigned(m_flags) & unsigned(Flag_Clipped)); }
    void setClipped(bool clipped) { setFlag(Flag_Clipped, clipped); }

    int32_t sourceClipX() const { return m_sourceClipX; }
    int32_t sourceClipY() const { return m_sourceClipY; }
    void setSourceClip(int32_t x, int32_t y);
    void clearSourceClip();

    FontCatalogue& fonts() { return m_fonts; }
    const FontCatalogue& fonts() const { return m_fonts; }

private:
    void setFlag(Flag mask, bool set) {
        if (set)
            m_flags = Flag(unsigned(m_flags) | unsigned(mask));
        else
            m_flags = Flag(unsigned(m_flags) & ~unsigned(mask));
    }

private:
    const UserRectangle* m_currentRect;

    // DSC bbox in integer PostScript points.
    // It's a whole-document bbox; the union of every page's bbox.
    // Note: x1/y1 are inclusive.
    Rect<Unit>     m_boundingBox;

    FontCatalogue  m_fonts;

    Flag           m_flags;

    int32_t        m_sourceClipX;
    int32_t        m_sourceClipY;
};

} // namespace PS
DEFINE_ENUM_BITWISE_OPERATORS(PS::Document::Flag);

#endif
