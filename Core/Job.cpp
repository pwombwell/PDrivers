#include "PDriver.h"
#include "Job.h"

#include "Workspace.h"

#include <string.h>

CoreJobWS::CoreJobWS(FileHandle file, bool illustration, CoreWS& ws)
    : jobhandle(file)
    , copiestodo(0)
    , usersbg(0)
    , jobspriteparams()
    , info(ws.globalInfo)
    , pageSize(ws.pageSize)
    , numberofpages(0)
    , disabled(Disabled_NoPage)
    , illustrationjob(illustration)
#if DoFontSpriteVdu
    , doingfontplot(false)
#endif
    , fontplotseqlen(0)
    , m_cursorControl(0)
    , currentsprite()
    , fontcoloffset(0)
    , m_persistentError(false)
{
    jobspriteparams.setToScreen();
    setDefaultDotPattern();

    memset(textbuffer, 0, sizeof(textbuffer));
    memset(fontpalette, 0xff, sizeof(fontpalette));
}

CoreJobWS::~CoreJobWS()
{
    clearRectangles();
}

MyError CoreJobWS::addBookmark(uint32_t, uint32_t, uint32_t, const Rect<OS::Unit>*,
                              const char*, uint32_t, uint32_t)
{
    return CoreWS::instance().messages.lookupError(ErrorBlock_PrintBadMiscOp);
}

MyError CoreJobWS::addLink(uint32_t, uint32_t, uint32_t, const Rect<OS::Unit>*, const char*)
{
    return CoreWS::instance().messages.lookupError(ErrorBlock_PrintBadMiscOp);
}

MyError CoreJobWS::addLinkTarget(uint32_t, uint32_t, uint32_t, const Rect<OS::Unit>*)
{
    return CoreWS::instance().messages.lookupError(ErrorBlock_PrintBadMiscOp);
}

// `clearrectangles` releases the user rectangle list for this page.
void CoreJobWS::clearRectangles()
{
    UserRectangle* rect;

    while ((rect = rectlist.detachHead()) != nullptr)
        delete rect;
}

bool CoreJobWS::addNewUserRect(uint32_t id,
                               const Rect<OS::Unit>& box,
                               const Geometry::LinearTransform& transform,
                               const Point<OS::Millipoint>& bottomLeft,
                               uint32_t bgColour)
{
    UserRectangle* rect = new UserRectangle(id, box, transform,
                                            bottomLeft, bgColour);
    if (!rect)
        return false;

    rectlist.addTail(rect);

    return true;
}

// `defaultdotpattern`
void CoreJobWS::setDefaultDotPattern()
{
    memset(dottedpattern, 0xAA, sizeof(dottedpattern));
    dottedlength = sizeof(dottedpattern);
#if RealDottedLines
    m_dottedPhase = 0;
    m_dottedSpan.leading = 0;
    m_dottedSpan.visible = 0;
    m_dottedSpan.trailing = 0;
#endif
}

void CoreJobWS::setDotPattern(const uint8_t* pattern)
{
    memcpy(dottedpattern, pattern, sizeof(dottedpattern));
}

#if RealDottedLines
// `DotDash20` reloads the configured pattern only when a cycle is exhausted.
void CoreJobWS::advanceDotDash(int64_t pixels)
{
    const int64_t bits = m_dottedPhase + pixels;
    if (pixels != 0 && (m_dottedPhase == 0 || bits >= dottedlength))
        memcpy(m_dottedCycle, dottedpattern, sizeof(m_dottedCycle));

    m_dottedPhase = bits % dottedlength;
}

// `AdvanceDotPattern` drops whole cycles before checking for a reload.
void CoreJobWS::skipDotDash(int64_t pixels)
{
    advanceDotDash(pixels % dottedlength);
}
#endif
