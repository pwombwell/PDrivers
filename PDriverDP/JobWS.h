#ifndef PDRIVERDP_JOBWS_H
#define PDRIVERDP_JOBWS_H

#include <stddef.h>
#include <stdint.h>

#include "Core/ColTrans.h"
#include "Core/Job.h"

/* PDriverDP.JobWS -> C */

#ifndef max_passes
/* Must match the assembler build configuration. */
#define max_passes 0u
#endif

struct JobWS {
    /* Core job workspace is embedded at the start. */
    CoreJobWS core;

    /* Job configuration copied from global workspace. */
    uint8_t job_dump_depth;
    uint8_t job_interlace;
    uint8_t job_x_interlace;
    uint8_t job_passes_per_line;
    uint8_t job_strip_type;
    uint8_t job_output_bpp;
    uint8_t job_no_passes;
    uint8_t job_pass;

    uint32_t job_pdumper_word;

    uint8_t job_strings[244];
    uint32_t job_configureword;
    uint32_t job_pdumper_pointer;
    uint32_t job_pdumper_number;

    uint32_t job_leftmargin;

    uint8_t job_rotation_id;
    uint8_t _pad_rotation[3];

    uint32_t job_sprheadsize;
    uint32_t job_sprblocksize;

    uint32_t job_print_area[4];
    uint32_t job_linelength;

    uint8_t job_halftoneX;
    uint8_t job_halftoneY;
    uint8_t job_halftoneCells;
    uint8_t job_htonealign;

    uint32_t job_sarea_change;      // amount we have changed system sprite area by
    Sprite::Area* job_spritearea;   // which sprite area we are using

    Sprite::Id job_linebuffer[(max_passes + 2)]; // name(s) of/pointer to our sprite for buffering lines

    Sprite::Id* job_currentbuffer;  // Pointer to (name of) sprite we are currently redirecting output to
    Sprite::Id  job_rotationbuffer; // name of/pointer to sprite we redirect to for rotation via 90 or 270

    uint32_t job_clipwidth;
    OSSpriteOp::VDUContext job_savedVDUstate;
    uint32_t job_clipheight;
    OSSpriteOp::SaveArea* job_VDUsavearea;
    uint32_t job_currentrect;
    uint32_t job_totalheight;
    uint32_t job_currentline;
    uint32_t job_topmargin;
    uint32_t job_currentXscale;
    uint32_t job_currentYscale;
    uint32_t job_currentXoffset;
    uint32_t job_currentYoffset;

    /* Temp space for dump routine. */
    uint32_t job_stepalong;
    uint8_t job_hthorpos;
    uint8_t job_hthorposc;
    uint8_t job_stashpass;
    uint8_t job_saved_pignore;

    /* Font coordinate block used at paint time. */
    uint8_t job_FontCoordBlock[(4 * 4) + (4 * 4)];

    union {    
        uint32_t job_DrawMatrix[6]; /* Draw transformation. */
        Sprite::Id* multipass;
    } matrix;

    /* Path space for plot code transformation. */
    uint8_t job_path[4 * (3 * 3 + 5 * 7 + 1 * 1)];
    uint8_t job_dashpattern[(64 + 2) * 4];
    uint32_t job_dashstyle;

    /* Sprite transformation. */
    uint8_t job_spritescale[8 * 4];

    /* Font handling workspace. */
    uint8_t job_slaved_fonts[256];
    uint8_t job_prevfontscale[8];
    uint8_t job_fonttranslation[8];

    uint32_t job_fontFG;
    uint32_t job_fontBG;
    uint8_t job_font_fgGCOL;
    uint8_t job_fontcoloffset;
    uint8_t job_buffer_marked;
    uint8_t _pad_fontflags;

    /* ColourTrans 32K table (4 words). */
    ColourTransBlock32K colourTrans32K; // ours are three... What's the extra for?
    uint32_t colourTrans32K_4;
};

/* Aliases / equates from assembler. */
#define job_spritetrans job_dashpattern
#define job_fontchunkbuffer job_path
#define job_fcbufflen \
    (offsetof(JobWS, job_dashstyle) - \
     offsetof(JobWS, job_path))

#endif
