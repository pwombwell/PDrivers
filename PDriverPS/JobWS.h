#ifndef PDRIVERPS_JOBWS_H
#define PDRIVERPS_JOBWS_H

#include <stdint.h>

#include "PDriverPS.h"
#include "Core/Workspace.h"

#include "PDriverV/Font.h"

/* PDriverPS.JobWS -> C */

typedef struct PDriverPSJobWorkspace {
    /* Core job workspace is embedded at the start. */
    CoreJobWorkspace core;

    CoreUserRectangle *currentrect;

    /* Job level bounding box: left, bottom, right, top. */
    int32_t jobboundingbox[4];

#if PSCoordSpeedUps
    uint32_t realcolour;
#endif

    /* Current colour stack. */
    uint32_t currentcolptr;
    uint32_t currentcols[7];

#if PSTextSpeedUps
    FontHandle *currentfontptr;
    FontHandle currentfonts[7];
#endif

    /* Current font colour settings. */
    uint32_t absfontcols;
    uint32_t bgfontrgb;
    uint32_t fgfontrgb;
    uint32_t bgfontgcol;
    uint32_t fgfontgcol;
    uint32_t fgfontoff;

    /* Checkpoint font colour settings. */
    uint32_t absfontcols2;
    uint32_t bgfontrgb2;
    uint32_t fgfontrgb2;
    uint32_t bgfontgcol2;
    uint32_t fgfontgcol2;
    uint32_t fgfontoff2;

    /* Start position of current VDU 5 string. */
    int32_t startofvdu5str[2];

    /* VDU 5 chars defined table. */
    uint32_t vducharsdefined[7];

#if PSCoordSpeedUps
    uint32_t coordsystem;
    int32_t coordscaleX;
    int32_t coordscaleY;
#endif

    /* Declared fonts list head. */
    DeclaredFont* declaredfonts;

    /* Job flags. */
    uint8_t jobusectrld;
    uint8_t jobverbose;
    uint8_t jobaccents;
    uint8_t jobclipped;
    uint8_t joblevel2;
    uint8_t sendprologue;
    uint8_t _pad_flags[2];

    /* Source clipping offsets. */
    int32_t sourceclip_x;
    int32_t sourceclip_y;

    /* Font handle -> PostScript name mapping. */
    const char* fontmapping[256];

    /* Pixel values table (allocated on demand; must be last).
     * Norcroft C++ front-end does not accept flexible array members. */
    uint32_t pixelvalues[1];
} PDriverPSJobWorkspace;

#endif
