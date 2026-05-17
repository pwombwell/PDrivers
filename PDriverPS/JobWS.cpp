#include "Core/PDriver.h"
#include "JobWS.h"

static MyError psEmitFontUnit(OutputBuffer& output,
                              uint32_t scaleX,
                              uint32_t scaleY)
{
    MyError err;

    if ((err = output.numSpace(scaleX)) != nullptr)
        return err;
    if ((err = output.num(scaleY)) != nullptr)
        return err;
    return output.str("TS\n");
}

// Not currently used to maintain diff equivalence with Acorn's PDriver.
// See `draw_outputtransformandflatness`.
static MyError psEmitDrawUnit(OutputBuffer& output,
                              const Draw::Matrix& matrix,
                              Offset<OS::Unit> translation)
{
    MyError err;

    if (translation.dx != 0 || translation.dy != 0) {
        if ((err = output.numSpace(translation.dx)) != nullptr)
            return err;
        if ((err = output.numSpace(translation.dy)) != nullptr)
            return err;
        if ((err = output.str("T\n")) != nullptr)
            return err;
    }

    if ((err = output.numSpace(matrix.a.raw())) != nullptr)
        return err;
    if ((err = output.numSpace(matrix.b.raw())) != nullptr)
        return err;
    if ((err = output.numSpace(matrix.c.raw())) != nullptr)
        return err;
    if ((err = output.numSpace(matrix.d.raw())) != nullptr)
        return err;
    if ((err = output.numSpace(matrix.e.raw())) != nullptr)
        return err;
    if ((err = output.numSpace(matrix.f.raw())) != nullptr)
        return err;

    return output.str("DM\n");
}

static const GraphicsContext::Settings gcSettings = {
    "GS\n", "GR\n", "S\n", "R\n", psEmitFontUnit, psEmitDrawUnit
};

JobWS::JobWS(FileHandle file, bool illustration, PDriverWS& ws)
    : CoreJobWS(file, illustration, ws)
    , m_output(file)
    , m_gc(m_output, gcSettings)
    , m_document(ws.m_flags, illustration, ws.m_level, jobfontlist)
    , m_chunkPainter(*this)
{ }
