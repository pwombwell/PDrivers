#include "Core/PDriver.h"
#include "JobWS.h"

static const GraphicsContext::Settings gcSettings = {
    "GS\n", "GR\n", "S\n", "R\n"
};

JobWS::JobWS(FileHandle file, bool illustration, PDriverWS& ws)
    : CoreJobWS(file, illustration, ws)
    , m_output(file)
    , m_gc(m_output, gcSettings)
    , m_document(ws.m_flags, illustration, ws.m_level, jobfontlist)
    , m_chunkPainter(*this)
{ }
