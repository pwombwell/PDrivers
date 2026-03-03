#ifndef CORE_WORKSPACE_H
#define CORE_WORKSPACE_H

#include <stdint.h>

#include "kernel.h"
#include "PDriver.h"
#include "Constants.h"
#include "OS.h"

/* s.Core.Workspace -> C
 * Layout mirrors Core/Workspace.s.
 */

struct CoreFontBlockHeader;
struct CoreJobWorkspace;
struct CoreUserRectangle;

typedef struct CoreGlobalWorkspace {
    /* current print job handle/workspace and list head */
    FileHandle currenthandle;
    struct CoreJobWorkspace *currentws; /* NULL if there is no current job. */
    struct CoreJobWorkspace *printjoblist;

    /* intercept/passthrough flags */
    uint8_t intercepting;
    uint8_t shouldintercept;
    uint8_t passthrough;
    uint8_t wimpreportflag;

    /* MessageTrans workspace (4 words + bool to flag if open) */
    bool MessagesOpen : 1;
    MessageTransBlock MessagesBlock;
    /* Pointer to shared messages (between all loaded PDriver modules). */
    struct SharedMessages *SharedMessages;

    /* Last parameters used to switch output to a sprite. */
    uint32_t spriteparams[4];

    /* Global PDriver_Info. */
    struct GlobalPDriverInfo : PDriverInfo {
        // size of name string (if != nullptr), including terminator.
        uint32_t    nameLength;
    } globalInfo;

    /* Global PDriver_PageSize (keep adjacent, in order). */
    PDriverPageSize pageSize;

    /* Workspace used by PDriver_MiscOp to allocate records for fonts. */
    struct CoreFontBlockHeader *fontlist;

    /* Font_Paint intercept workspace (keep groups adjacent, in order). */
    FontHandle fontpaint_initfont;
    const uint8_t *fontpaint_stringaddr;
    uint32_t fontpaint_initflags;
    int32_t fontpaint_startpos[2];

    int32_t fontpaint_paintxy[2];
    int32_t fontpaint_paintendxy[2];

    FontHandle fontpaint_font;
    uint32_t fontpaint_flags;

    int32_t fontpaint_ulpos;
    int32_t fontpaint_ulthick;

    int32_t fontpaint_spaceaddX;
    int32_t fontpaint_spaceaddY;
    int32_t fontpaint_charaddX;
    int32_t fontpaint_charaddY;

    int32_t fontpaint_ruboutbox[4];

    int32_t fontpaint_ruboutstart;
    int32_t fontpaint_ruboutend;

    int32_t fontpaint_lastcharacter;
    int32_t fontpaint_maxhoffset;
    int32_t fontpaint_maxvoffset;
    int32_t fontpaint_spacecount;

    int32_t fontpaint_initmatrix[6];
    int32_t fontpaint_matrix[6];

    /* ColourTrans workspace */
    uint32_t ctrans_selgentab_R5;  // Flags. R5 for _SelectTable or _GenerateTable

    /* JPEG intercept workspace */
    uint32_t jpeg_ctransflag;
    uint32_t jpeg_maxmemory;

    /* Counting pass */
    uint32_t counting_pass;
    struct CoreUserRectangle *counting_nextrect;

    /* mjs fudge */
    uint8_t pdriver_dp_max_mem_buff[32];

    /* Temp RMA block to release on soft break */
    void *temprmablock;

    /* VDU pass-down params */
    uint32_t vdupassdownparams[3];

    /* Escape handling */
    uint8_t escapedepth;
    uint8_t oldescapestate;
    uint8_t oldescapeeffect;
    uint8_t _pad_escape;

    EnvironmentHandler oldescapehandler;

    /* Transformed sprite/JPEG intercept workspace (max size). */
    uint32_t spriteinterceptws[8];
    /* Aliases in assembly:
     * spritetransnewmatrix, spritetranscoords
     * JPEGtransnewmatrix, JPEGtranscoords
     */

#if Medusa
    /* Buffer for error messages (persists beyond job deletion). */
    _kernel_oserror globalerrorbuffer;
#endif

    /* MessageTrans error block is avoided; use raw buffer instead. */
    _kernel_oserror error_buffer;

    /* Printer-specific global workspace follows in memory. */
} CoreGlobalWorkspace;

typedef union CoreJobErrorBuffer {
    _kernel_oserror error;
    char textbuffer[textbufferlen];
} CoreJobErrorBuffer;

/* Print job workspace.
 * Note: In the assembler, R11 points at jobhandle (offset errorbufferlen from
 * the start of this struct). In C, CoreJobWorkspace * points at errorbuffer.
 */
typedef struct CoreJobWorkspace {
    /* errorbuffer / textbuffer overlaid. */
    CoreJobErrorBuffer errorbuffer;

    uint32_t jobhandle;
    struct CoreJobWorkspace *joblink;
    uint32_t copiestodo;
    struct CoreUserRectangle *rectlist;

    uint32_t usersbg;

    int32_t usersoffset[2];
    int32_t usersbox[2];
    int32_t userstransform[4];
    int32_t usersbottomleft[2];

    uint32_t jobspriteparams[4];

    /* PDriver_Info. */
    PDriverInfo info;

//    void *info_nameblock;

    /* PDriver_PageSize. */
    PDriverPageSize pageSize;

    struct CoreFontBlockHeader *jobfontlist;

    uint32_t numberofpages;

    int32_t origin[2];
    int32_t thispoint[2];
    int32_t oldpoint[2];
    int32_t olderpoint[2];
    int32_t oldestpoint[2];

    int32_t graphicswindow[4];

    int32_t fgmode;
    int32_t fggcol;
    int32_t fgrgb;
    int32_t bgmode;
    int32_t bggcol;
    int32_t bgrgb;
    int32_t lgbpp;

    uint32_t currxeig;
    uint32_t curryeig;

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
    uint8_t persistenterror;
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
} CoreJobWorkspace;

/* User-specified rectangle definition (R9-relative in assembler). */
typedef struct CoreUserRectangle {
    struct CoreUserRectangle *nextrectangle;
    uint32_t rectangleid;
    uint32_t rectanglebg;

    int32_t rectoffset[2];
    int32_t rectbox[2];
    int32_t recttransform[4];
    int32_t rectbottomleft[2];
} CoreUserRectangle;

/* MiscOp add-font block header (followed by variable-length strings). */
typedef struct CoreFontBlockHeader {
    struct CoreFontBlockHeader *fontblock_next;
    uint32_t fontblock_size;

    // This is a copy of the data passed by the user, first is the flags
    // followed by a pointer to the alien name within the block (for speedy
    // lookup).  The RISC OS name is stored prior to the alien after the
    // address of the alien block.

    uint32_t fontblock_flags;
    char* fontblock_alienname;

    /* fontblock_namestart follows immediately in memory. */
    char* nameStart() const { return (char*)this + sizeof(*this); }

    char* alienstart() const { return fontblock_alienname; }
} CoreFontBlockHeader;

#endif
