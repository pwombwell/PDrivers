#ifndef CORE_JOB_H
#define CORE_JOB_H

#include "FontBlock.h"
#include "PDriver.h"
#include "RLib/Geometry.h"
#include "ScreenVars.h"
#include "UserRectangle.h"
#include "Vdu5State.h"
#include "WrchState.h"

#include "RLib/OS/Sprite.h"

class JobWS;

// Print job. Probably rename JobCore?
class CoreJobWS {
public:
    JobWS& jobWS(); // Cast to subclass.

    // Subroutine to make a persistent error, normally adding a suffix.
    MyError makePersistentError(MyError srcError, CoreWS& ws);

    // Subroutine to make a persistent error, not adding a suffix.
    MyError makePersistentNoSuffix(MyError srcError);

    // Subroutine to return a persistent error, if it exists.
    MyError checkPersistentError() const;

    void clearPersistentError() { m_persistentError = false; }



public:
    // Original ARM had union of textbuffer and errorbuffer, but
    // errorbuffer hasn't been used since pre-Medusa.
    char textbuffer[textbufferlen];

    // In the original ARM implementation, r11 actually points here, so
    // 'errorbuffer' is a -ve offset. Increases reach, I suppose.

    uint32_t jobhandle;
    struct CoreJobWS *joblink;

    // The number of copies of the current page that remain to be done. When this
    // location is zero, it indicates that there is no current page.
    uint32_t copiestodo;
    UserRectangleList rectlist;

    // The background colour for the current rectangle.
    uint32_t usersbg;

    // The user's co-ordinates for the bottom left corner of the box currently
    // being plotted, and its size. Units are untransformed OS co-ordinates
    // (i.e. 1/180 inch if the transformation is the identity) in both cases.
    Point<OS::Unit> usersoffset;
    Point<OS::Unit> usersbox;

    // The user's transformation for the current rectangle, as supplied.
    // Dimensionless, fixed binary with 16 binary places.
    Base::Fixed<16> userstransform[4];

    // Where the user wants the bottom left corner of the current rectangle to go.
    // Units are millipoints.
    Point<OS::Millipoint> usersbottomleft;

    // r0-r3 of internal OS_SpriteOp calls for interception checks.
    Sprite::VDUContext jobspriteparams;

    // PDriver_Info.
    PDriverInfo info;

//    void *info_nameblock;

    // PDriver_PageSize.
    PDriverPageSize pageSize;

    FontBlockList jobfontlist;

    uint32_t numberofpages;

    Point<OS::Unit> origin;
    Point<OS::Unit> thispoint;
    Point<OS::Unit> oldpoint;
    Point<OS::Unit> olderpoint;
    Point<OS::Unit> oldestpoint;

    IntRect graphicswindow;

    ScreenVars screenVars;

    uint8_t dottedpattern[8];

    Vdu5State m_vdu5;

    WrchState m_wrch;

    Disabled disabled;
    uint8_t illustrationjob;

#if DoFontSpriteVdu
    uint8_t doingfontplot;
#endif

    uint8_t fontplotseqlen;
    uint8_t cursorcontrol;
    uint8_t dottedlength;

    uint32_t currentsprite[3];

    uint32_t fontcoloffset;

#if FontColourFixes
    int32_t fontpalette[32]; /* 2 * 16 words */
#else
    int32_t fontpalette[48]; /* 3 * 16 words */
#endif

    /* Printer-specific job workspace follows in memory. */

    Vdu5State& vdu5() { return m_vdu5; }
    const Vdu5State& vdu5() const { return m_vdu5; }

    WrchState& wrch() { return m_wrch; }
    const WrchState& wrch() const { return m_wrch; }

private:
    bool m_persistentError; // `persistenterror`
};

// Include from the implementation's directory.
#include "JobWS.h"

#endif
