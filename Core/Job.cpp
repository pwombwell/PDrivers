#include "PDriver.h"
#include "Job.h"

#include "Workspace.h"

#include <string.h>

CoreJobWS::CoreJobWS(FileHandle file, bool illustration, CoreWS& ws)
    : jobhandle(file)
    , joblink(nullptr)
    , copiestodo(0)
    , usersbg(0)
    , jobspriteparams()
    , info()
    , pageSize(ws.pageSize)
    , numberofpages(0)
    , disabled(Disabled_NoPage)
    , illustrationjob(illustration)
#if DoFontSpriteVdu
    , doingfontplot(false)
#endif
    , fontplotseqlen(0)
    , m_cursorControl(0)
    , dottedlength(0)
    , currentsprite()
    , fontcoloffset(0)
    , m_persistentError(false)
{
    info.pixelResX = ws.globalInfo.pixelResX;
    info.pixelResY = ws.globalInfo.pixelResY;
    info.features = ws.globalInfo.features;
    info.printerName = nullptr;
    info.htoneResX = ws.globalInfo.htoneResX;
    info.htoneResY = ws.globalInfo.htoneResY;
    info.printer = ws.globalInfo.printer;

    jobspriteparams.setToScreen();

    memset(textbuffer, 0, sizeof(textbuffer));
    memset(dottedpattern, 0, sizeof(dottedpattern));
    memset(fontpalette, 0xff, sizeof(fontpalette));
}

void CoreJobWS::clearRectangles()
{
    rectlist.empty();
}
