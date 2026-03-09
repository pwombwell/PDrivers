#ifndef CORE_JOB_H
#define CORE_JOB_H

#include "FontBlock.h"
#include "PDriver.h"
#include "ScreenVars.h"
#include "UserRectangle.h"

#include "RLib/OSSpriteOp.h"

class JobWS;

// Print job global workspace.
class CoreJobWS {
public:
    JobWS& jobWS(); // Return subclass.

    // errorbuffer / textbuffer overlaid.
    union {
        _kernel_oserror error;
        char textbuffer[textbufferlen];
    } errorbuffer;

    // In the original ARM implementation, r11 actually points here, so
    // 'errorbuffer' is a -ve offset. Increases reach, I suppose.

    uint32_t jobhandle;
    struct CoreJobWS *joblink;
    uint32_t copiestodo;
    UserRectangleList rectlist;

    uint32_t usersbg;

    int32_t usersoffset[2];
    int32_t usersbox[2];
    int32_t userstransform[4];
    int32_t usersbottomleft[2];

    // r0-r3 of internal OS_SpriteOp calls for interception checks.
    OSSpriteOp::VDUContext jobspriteparams;

    /* PDriver_Info. */
    PDriverInfo info;

//    void *info_nameblock;

    /* PDriver_PageSize. */
    PDriverPageSize pageSize;

    FontBlockList jobfontlist;

    uint32_t numberofpages;

    int32_t origin[2];
    int32_t thispoint[2];
    int32_t oldpoint[2];
    int32_t olderpoint[2];
    int32_t oldestpoint[2];

    int32_t graphicswindow[4];

    ScreenVars screenVars;

    uint8_t dottedpattern[8];

    int32_t vdu5charsize[2];
    int32_t vdu5charspace[2];
    int32_t vdu5charadvance[2];
    int32_t vdu5lineadvance[2];
    int32_t vdu5autoadvance[2];

    uint8_t wrchqueuepos;
    uint8_t wrchinitchar;
    uint8_t textbufferpos;

    uint8_t wrchqueue[9];

    uint8_t disabled;
    bool persistenterror;
    uint8_t illustrationjob;

#if DoFontSpriteVdu
    uint8_t doingfontplot;
#endif

    uint8_t fontplotseqlen;
    uint8_t cursorcontrol;
    uint8_t dottedlength;

#if DoFontSpriteVdu
    uint8_t _pad_flags;
#else
    uint8_t _pad_flags[2];
#endif

    uint32_t currentsprite[3];

    uint32_t fontcoloffset;

#if FontColourFixes
    int32_t fontpalette[32]; /* 2 * 16 words */
#else
    int32_t fontpalette[48]; /* 3 * 16 words */
#endif

    /* Printer-specific job workspace follows in memory. */
};

// Include from the implementation's directory.
#include "JobWS.h"

#endif
