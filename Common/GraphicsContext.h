#ifndef COMMON_GRAPHICSCONTEXT_H
#define COMMON_GRAPHICSCONTEXT_H

#include "RLib/RLib.h"
#include "RLib/Draw.h"

#include <stdint.h>

class OutputBuffer;

using namespace Geometry;

// PostScript and PDF assume 72pt/inch. RISC OS PDrivers use 180 OS units/inch
// for most plotting, or 400 millipoints/inch for text plotting (this can be
// changed with Font_SetScaleFactor, but it breaks most of the desktop).
//
// PDriverPS and PDriverPDF use three corresponding scale factors and lazily
// switches between two of them - this allows most values to be output as
// integers.
//
// To switch to font units, the current gc is saved (pushed), and the scale
// factor calculated and set. To restore to OS units, the gc is just popped.
//
// The PostScript prologue helps with these, but the PDF PDriver has to
// scale these directly.

class GraphicsContext
{
public:
    struct State {
        uint32_t    m_colour;
        FontHandle  m_font;
    };

    uint32_t currentColour() const { return m_current->m_colour; }
    FontHandle currentFont() const { return m_current->m_font; }
    uint32_t fontScaleX() const { return m_fontScaleX; } // Only if m_unit == CoordsUnit_Font.
    uint32_t fontScaleY() const { return m_fontScaleY; } // Only if m_unit == CoordsUnit_Font.

    State& current() { return *m_current; }
    const State& current() const { return *m_current; }

    // OS::Units are the norm. These lazily switch between them so
    // sequences of lots of text, or Draw operations, don't emit local
    // tranforms for every operation.
    // PostScript doesn't currently use lazy transforms for Draw, to maintain
    // 'diff' equivalence with Acorn's PDriverPS.

    // `ensure_OScoords`
    MyError ensureOSUnit() {
        if (m_coordsUnit != CoordsUnit_OS) {
            m_coordsUnit = CoordsUnit_OS;
            return restore();
        }
        return nullptr;
    }
    MyError ensureFontUnit();   // `ensure_textcoords` // for lazy switch
    MyError ensureDrawUnit(const Draw::Matrix* matrix,
                           Offset<OS::Unit> translation); // Lazy switch.

    MyError save();             // `output_gsave`
    MyError restore();          // `output_grestore`

    // PostScript only - save VM state (to restore for next page).
    MyError saveVM();           // `output_save`
    MyError restoreVM();        // `output_restore`

    void invalidate(FontHandle font);

public:
    typedef MyError (*EmitFontUnitFn)(OutputBuffer& output,
                                      uint32_t scaleX,
                                      uint32_t scaleY);

    typedef MyError (*EmitDrawUnitFn)(OutputBuffer& output,
                                      const Draw::Matrix& matrix,
                                      Offset<OS::Unit> translation);

    // For a Job subclass to create.
    struct Settings {
        const char* m_save;         // Save graphics state.
        const char* m_restore;      // Restore graphics state.

        const char* m_saveVM;       // Save VM state (PS only).
        const char* m_restoreVM;    // Restore VM state (PS only).

        EmitFontUnitFn m_emitFontUnit;
        EmitDrawUnitFn m_emitDrawUnit;
    };
    GraphicsContext(OutputBuffer& output, const Settings& settings);

private:
    GraphicsContext(const GraphicsContext& rhs) = delete;

    MyError save(const char* s);    // `output_savecommon`
    MyError restore(const char* s); // `output_restorecommon`

    enum { ContextCount = 7 };

private:
    OutputBuffer&   m_output;
    const Settings& m_settings;

    State*           m_current;
    State            m_contexts[ContextCount];

    // In a graphics context model these ought to go to in State, but it's
    // somewhat pointless as they're lazy - they can't be nested (matches asm).
    enum CoordsUnit { CoordsUnit_OS, CoordsUnit_Font, CoordsUnit_Draw };
    CoordsUnit       m_coordsUnit;
    uint32_t         m_fontScaleX; // Only if m_unit == CoordsUnit_Font.
    uint32_t         m_fontScaleY; // Only if m_unit == CoordsUnit_Font.
    Draw::Matrix     m_drawMatrix;       // Only if m_unit == CoordsUnit_Draw.
    Offset<OS::Unit> m_drawTranslation;  // Only if m_unit == CoordsUnit_Draw.

    // Strings to push/save the graphics context - different for PS and PDF.
    const char*      m_saveString;
    const char*      m_restoreString;
};

#endif
