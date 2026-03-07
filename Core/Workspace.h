#ifndef CORE_WORKSPACE_H
#define CORE_WORKSPACE_H

#include "PDriver.h"
#include "Constants.h"
#include "OS.h"
#include "FontBlock.h"

#include "RLib/MessageTrans.h"

struct CoreJobWS;
struct UserRectangle;

class PDriverWS;

typedef MessageTrans::Block MessageTransBlockBase; // For Norcroft.
struct SharedMessages : MessageTransBlockBase {
    uint32_t refCount;
};

class CoreWS {
public:
    PDriverWS& toPDriverWS();
    const PDriverWS& toPDriverWS() const;

    /* current print job handle/workspace and list head */
    FileHandle currenthandle;
    struct CoreJobWS *currentws; /* nullptr if there is no current job. */
    struct CoreJobWS *printjoblist;

    /* intercept/passthrough flags */
    uint8_t intercepting;
    uint8_t shouldintercept;
    uint8_t passthrough; // Should be Passthrough, but that's currently 32bit.
    uint8_t wimpreportflag;

#if 0
    // MessageTrans workspace (4 words + bool to flag if open - in BlockState)
    // Only used if PrivMesssages <> "" (or, in C++, #ifndef). However, this
    // code path is nonsense in the original ARM code - it corrupts, and
    // uses incorrect, registers.
    MessageTrans::BlockState privateMessages;
#endif

    /* Pointer to shared messages (between all loaded PDriver modules). */
    struct SharedMessages *sharedMessages;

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
    FontBlockList fontlist;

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
    UserRectangle *counting_nextrect;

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
};

// Include from the implementation's directory.
#include "GlobalWS.h"

#endif
