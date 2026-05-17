#include "JobWS.h"

#include "Private.h"

// Norcroft requires the '='.
static const GraphicsContext::Settings gcSettings = {
    "q\n", "Q\n", nullptr, nullptr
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
