#include "JobWS.h"

#include "Private.h"

static MyError pdfEmitFontUnit(OutputBuffer& output,
                               uint32_t scaleX,
                               uint32_t scaleY)
{
    MyError err;
    // Font units are in millipoints with an adjustable scale factor that
    // is usually 400 (the desktop really doesn't work well if it's not 400).
    // So there are 400 millipoints per OS unit. Apply a scale factor of
    // 1/scale (1/400) so the font paint code can use millipoints.
    // (this matches TS in Acorn's PostScript prologue).

    if ((err = output.writeReal(1, scaleX)) != nullptr)
        return err;
    if ((err = output.str(" 0 0 ")) != nullptr)
        return err;
    if ((err = output.writeReal(1, scaleY)) != nullptr)
        return err;

    return output.str(" 0 0 cm\n");
}

static MyError pdfEmitDrawUnit(OutputBuffer& output,
                               const Draw::Matrix& matrix,
                               Offset<OS::Unit> translation)
{
    MyError err;

    // Translation is in OS::Unit, so apply it before scaling to Draw units.
    if (translation.dx != 0 || translation.dy != 0) {
        if ((err = output.str("1 0 0 1 ")) != nullptr)
            return err;
        if ((err = output.numSpace(translation.dx)) != nullptr)
            return err;
        if ((err = output.numSpace(translation.dy)) != nullptr)
            return err;
        if ((err = output.str("cm\n")) != nullptr)
            return err;
    }

    // Scale the CTM so Draw::Unit path coordinates can be output as raw integers.
    if ((err = output.writeReal(matrix.a.raw(), 65536 * 256)) != nullptr)
        return err;
    if ((err = output.str(' ')) != nullptr)
        return err;
    if ((err = output.writeReal(matrix.b.raw(), 65536 * 256)) != nullptr)
        return err;
    if ((err = output.str(' ')) != nullptr)
        return err;
    if ((err = output.writeReal(matrix.c.raw(), 65536 * 256)) != nullptr)
        return err;
    if ((err = output.str(' ')) != nullptr)
        return err;
    if ((err = output.writeReal(matrix.d.raw(), 65536 * 256)) != nullptr)
        return err;
    if ((err = output.str(' ')) != nullptr)
        return err;
    if ((err = output.writeReal(matrix.e.raw(), 256)) != nullptr)
        return err;
    if ((err = output.str(' ')) != nullptr)
        return err;
    if ((err = output.writeReal(matrix.f.raw(), 256)) != nullptr)
        return err;

    return output.str(" cm\n");
}

// Norcroft requires the '='.
static const GraphicsContext::Settings gcSettings = {
    "q\n", "Q\n", nullptr, nullptr, pdfEmitFontUnit, pdfEmitDrawUnit
};

JobWS::JobWS(FileHandle file, bool illustration, PDriverWS& ws)
    : CoreJobWS(file, illustration, ws)
    , m_output(file)
    , m_gc(m_output, gcSettings)
    , m_fontHandleNameCache(ws.fontlist)
    , m_chunkPainter(*this)
{ }

JobWS::~JobWS()
{
    // This has drifted from PDriverPS. Make them the same again.
    DeclaredFont* font;
    while ((font = declaredfonts.detachHead()) != nullptr)
        delete font;
}

MyError
JobWS::init(const char* title)
{
    MyError err;

#if PSDebugManageJ
    Output& output(job.output());

    if ((err = output.str("% managejob_init\n")) != nullptr)
        return err;
#endif

    jobaccents = false;

    jobclipped = false;
    jobbaseclip = 0;

    // Set up the font mapping table.
    if (!m_fontHandleNameCache.init())
        return MyError::OOM();
    clearMappedFonts();

    // VDU5 character cache starts empty.
    memset(vducharsdefined, 0, sizeof(vducharsdefined));
    memset(vduchardata, 0, sizeof(vduchardata));

    if ((err = pdf_begin_document(*this, title)) != nullptr)
        return err;

    return nullptr;
}
