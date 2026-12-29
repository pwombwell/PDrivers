#include "GraphicsContext.h"

#include "OutputBuffer.h"

#include "RLib/MessageTrans.h"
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
        return ErrorBlock_saveoverflowdisaster.header;

    MyError err = m_output.str(s);
    if (err)
        return err;

    State* current = m_current;
    m_current++;
    *m_current = *current; // Start the new context with the current colour and font.

    return nullptr;
}

// `output_restorecommon` (but with the error check at the start)
MyError GraphicsContext::restore(const char* s)
{
    if (m_current <= &m_contexts[0])
        return ErrorBlock_restoreunderflowdisaster.header;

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

// `ensure_textcoords` - Keep the current text coordinates if the scale agrees.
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

    // Restore OS coordinates before switching to a new text scale.
    if ((err = ensureOSUnit()) != nullptr)
        return err;

    m_coordsUnit = CoordsUnit_Font;
    m_fontScaleX = scaleX;
    m_fontScaleY = scaleY;

    if ((err = save()) != nullptr)
        return err;

    return m_settings.m_emitFontUnit(m_output, scaleX, scaleY);
}

// Lazy switch to raw Draw::Unit coordinates.
MyError GraphicsContext::ensureDrawUnit(const Draw::Matrix* matrix,
                                        Offset<OS::Unit> translation)
{
    MyError err;
    Draw::Matrix drawMatrix = matrix ? *matrix : Draw::Matrix::identity();

    if (m_coordsUnit == CoordsUnit_Draw &&
        m_drawMatrix == drawMatrix &&
        m_drawTranslation == translation)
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

    return m_settings.m_emitDrawUnit(m_output, drawMatrix, translation);
}
