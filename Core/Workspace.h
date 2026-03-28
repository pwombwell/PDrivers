#ifndef CORE_WORKSPACE_H
#define CORE_WORKSPACE_H

#include "PDriver.h"
#include "Constants.h"
#include "EscapeState.h"
#include "FontPaintState.h"
#include "Intercept.h"
#include "MsgCode.h"
#include "OS.h"
#include "FontBlock.h"

#include "RLibX/MessageTrans.h"

class CoreJobWS;
class JobWS;
struct UserRectangle;

class PDriverWS;

class CoreWS {
public:
    // Return any current job.
    CoreJobWS* getJob() { return currentws; }

    PDriverWS& toPDriverWS();
    const PDriverWS& toPDriverWS() const;

    /* current print job handle/workspace and list head */
    void* modulePrivateWord;
    FileHandle currenthandle;
    CoreJobWS* currentws; /* nullptr if there is no current job. */
    CoreJobWS* printjoblist;

    Interceptor m_interceptor;

    MsgCode messages;

    /* Last parameters used to switch output to a sprite. */
    Sprite::VDUContext spriteparams;

    /* Global PDriver_Info. */
    struct GlobalPDriverInfo : PDriverInfo {
        // size of name string (if != nullptr), including terminator.
        uint32_t    nameLength;
    } globalInfo;

    /* Global PDriver_PageSize (keep adjacent, in order). */
    PDriverPageSize pageSize;

    /* Workspace used by PDriver_MiscOp to allocate records for fonts. */
    FontBlockList fontlist;

    /* Font_Paint intercept workspace. Coordinates are millipoints. */
    FontPaintState m_fontPaint;

    /* ColourTrans workspace */
    uint32_t ctrans_selgentab_R5;  // Flags. R5 for _SelectTable or _GenerateTable

    /* JPEG intercept workspace */
    bool jpeg_ctransflag;    // limits scope of ColourTrans intercept for JPEGs.
    uint32_t jpeg_maxmemory; // max memory SpriteExtend requires for any JPEGs.

    // Counting pass. True if asking for rectangles only to count such things
    // as JPEG memory requirements
    bool counting_pass;
    UserRectangle *counting_nextrect;

    /* mjs fudge */
    uint8_t pdriver_dp_max_mem_buff[32];

    /* Temp RMA block to release on soft break */
    void *temprmablock;

    /* VDU pass-down params */
    uint32_t vdupassdownparams[3];

    /* Escape handling */
    EscapeState m_escapeState;

    /* Transformed sprite/JPEG intercept workspace (max size). */
    uint32_t spriteinterceptws[8];
    /* Aliases in assembly:
     * spritetransnewmatrix, spritetranscoords
     * JPEGtransnewmatrix, JPEGtranscoords
     */

    /* Printer-specific global workspace follows in memory. */

    FontPaintState& fontPaint() { return m_fontPaint; }
    const FontPaintState& fontPaint() const { return m_fontPaint; }
};

MyError allocatePDriverWS(CoreWS*& wsOut);
void freePDriverWS(CoreWS* ws);

inline CoreWS*& coreWsSlot(void* pw)
{
    return *(CoreWS**)pw;
}

inline CoreWS& coreWs(void* pw)
{
    return *coreWsSlot(pw);
}

inline const CoreWS& coreWs(const void* pw)
{
    return *(*(CoreWS* const*)pw);
}

// Include from the implementation's directory.
#include "GlobalWS.h"

#endif
