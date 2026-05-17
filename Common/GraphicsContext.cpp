#include "GraphicsContext.h"

#include "OutputBuffer.h"

#include "RLib/OS/Error.h"
#include "RLib/Font.h"

// Original has error checks only under a conditional DevelopmentChecks,
// but it seems sensible to always throw an error.

// Error number 0, as these are internal errors (as in the original).
#define ErrorNumber_saveoverflowdisaster 0
#define ErrorNumber_restoreunderflowdisaster 0

static MAKE_INTERNAT_ERROR_BLOCK(saveoverflowdisaster,
                                 "DISASTER: Too many 'save's or 'gsave's");

static MAKE_INTERNAT_ERROR_BLOCK(restoreunderflowdisaster,
                                 "DISASTER: Too many 'restore's or 'grestore's");

GraphicsContext::GraphicsContext(OutputBuffer& output, const Settings& settings)
    : m_output(output)
    , m_settings(settings)
    , m_coordsUnit(CoordsUnit_OS)
{
    m_current = &m_contexts[0];

    // Current colour and font are unknown.
    m_contexts[0].m_colour = 0xffffffffu;
    m_contexts[0].m_font = 0xffffffffu;
}

// `output_savecommon` (but with the error check at the start)
MyError GraphicsContext::save(const char* s)
{
    if (m_current >= &m_contexts[ContextCount - 1])
        return ErrorBlock_saveoverflowdisaster;

    MyError err = m_output.str(s);
    if (err)
        return err;

    State* current = m_current;
    m_current++;
    *m_current = *current; // copy previous entry

    return nullptr;
}

// `output_restorecommon` (but with the error check at the start)
MyError GraphicsContext::restore(const char* s)
{
    if (m_current <= &m_contexts[0])
        return ErrorBlock_restoreunderflowdisaster;

    MyError err = m_output.str(s);
    if (err)
        return err;

    m_current--;
    return nullptr;
}

// `output_gsave` (ie. save graphics state)
MyError GraphicsContext::save()
{
    return save(m_settings.m_save);
}

// `output_grestore` (ie. restore graphics state)
MyError GraphicsContext::restore()
{
    return restore(m_settings.m_restore);
}

// `output_save` (ie. save VM state, to restore at end of page)
MyError GraphicsContext::saveVM()
{
    return save(m_settings.m_saveVM);
}

// `output_restore` (ie. restore VM state, at end of page)
MyError GraphicsContext::restoreVM()
{
    return restore(m_settings.m_restoreVM);
}

void GraphicsContext::invalidate(FontHandle font)
{
    for (State* ctx = &m_contexts[0]; ctx <= m_current; ctx++) {
        if (ctx->m_font == font)
            ctx->m_font = 0xffffffffu;
    }
}

// `ensure_textcoords`
MyError GraphicsContext::ensureFontUnit()
{
    MyError err;

    uint32_t scaleX, scaleY;
    if ((err = Font::readScaleFactor(scaleX, scaleY)) != nullptr)
        return err;

    if (m_coordsUnit == CoordsUnit_Font &&
        m_fontScaleX == scaleX &&
        m_fontScaleY == scaleY)
    {
        return nullptr;
    }

    if ((err = ensureOSUnit()) != nullptr)
        return err;

    m_coordsUnit = CoordsUnit_Font;
    m_fontScaleX = scaleX;
    m_fontScaleY = scaleY;

    if ((err = save()) != nullptr)
        return err;

    // Font units are in millipoints with an adjustable scale factor that
    // is usually 400 (the desktop really doesn't work well if it's not 400).
    // So there are 400 millipoints per OS unit. Apply a scale factor of
    // 1/scale (1/400) so the font paint code can use millipoints.
    // (this matches TS in Acorn's PostScript prologue).

    if ((err = m_output.writeReal(1, scaleX)) != nullptr)
        return err;
    if ((err = m_output.str(" 0 0 ")) != nullptr)
        return err;
    if ((err = m_output.writeReal(1, scaleY)) != nullptr)
        return err;
    return m_output.str(" 0 0 cm\n");
}

static bool sameDrawTranslation(Offset<OS::Unit> a, Offset<OS::Unit> b)
{
    return a.dx == b.dx && a.dy == b.dy;
}

// Lazy switch to raw Draw::Unit coordinates.
MyError GraphicsContext::ensureDrawUnit(const Draw::Matrix* matrix,
                                        Offset<OS::Unit> translation)
{
    MyError err;
    Draw::Matrix drawMatrix = matrix ? *matrix : Draw::Matrix::identity();

    if (m_coordsUnit == CoordsUnit_Draw &&
        m_drawMatrix == drawMatrix &&
        sameDrawTranslation(m_drawTranslation, translation))
    {
        return nullptr;
    }

    if ((err = ensureOSUnit()) != nullptr)
        return err;

    m_coordsUnit = CoordsUnit_Draw;
    m_drawMatrix = drawMatrix;
    m_drawTranslation = translation;

    if ((err = save()) != nullptr)
        return err;

    // Translation is in OS::Unit, so apply it before scaling to Draw units.
    if (translation.dx != 0 || translation.dy != 0) {
        if ((err = m_output.str("1 0 0 1 ")) != nullptr)
            return err;
        if ((err = m_output.numSpace(translation.dx)) != nullptr)
            return err;
        if ((err = m_output.numSpace(translation.dy)) != nullptr)
            return err;
        if ((err = m_output.str("cm\n")) != nullptr)
            return err;
    }

    // Scale the CTM so Draw::Unit path coordinates can be output as raw integers.
    if ((err = m_output.writeReal(drawMatrix.a.raw(), 65536 * 256)) != nullptr)
        return err;
    if ((err = m_output.str(' ')) != nullptr)
        return err;
    if ((err = m_output.writeReal(drawMatrix.b.raw(), 65536 * 256)) != nullptr)
        return err;
    if ((err = m_output.str(' ')) != nullptr)
        return err;
    if ((err = m_output.writeReal(drawMatrix.c.raw(), 65536 * 256)) != nullptr)
        return err;
    if ((err = m_output.str(' ')) != nullptr)
        return err;
    if ((err = m_output.writeReal(drawMatrix.d.raw(), 65536 * 256)) != nullptr)
        return err;
    if ((err = m_output.str(' ')) != nullptr)
        return err;
    if ((err = m_output.writeReal(drawMatrix.e.raw(), 256)) != nullptr)
        return err;
    if ((err = m_output.str(' ')) != nullptr)
        return err;
    if ((err = m_output.writeReal(drawMatrix.f.raw(), 256)) != nullptr)
        return err;

    return m_output.str(" cm\n");
}
