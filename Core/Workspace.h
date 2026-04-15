#ifndef CORE_WORKSPACE_H
#define CORE_WORKSPACE_H

#include "PDriver.h"
#include "Constants.h"
#include "EscapeState.h"
#include "FontPaintState.h"
#include "Intercept.h"
#include "JobManager.h"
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
    static CoreWS& instance();

    CoreWS()
        : modulePrivateWord(nullptr)
        , ctrans_selgentab_R5(0)
        , jpeg_ctransflag(false)
        , jpeg_maxmemory(0)
        , m_countingPass(false)
        , counting_nextrect(nullptr)
        , m_interceptMgr(*this)
        , m_escapeState(m_interceptMgr, messages)
        , m_jobManager(*this)
    {}

    JobManager& jobMgr() { return m_jobManager; }
    const JobManager& jobMgr() const { return m_jobManager; }
    CoreJobWS*& currentJob() { return m_jobManager.currentRef(); }
    CoreJobWS* currentJob() const { return m_jobManager.current(); }

    InterceptManager& interceptMgr() { return m_interceptMgr; }

    PDriverWS& toPDriverWS();
    const PDriverWS& toPDriverWS() const;

    void* modulePrivateWord;

    /* current print job handle/workspace and list head */

    InterceptManager m_interceptMgr;

    MsgCode messages;

    /* Last parameters used to switch output to a sprite. */
    Sprite::VDUContext spriteparams;

    /* Global PDriver_Info. */
    struct GlobalPDriverInfo : PDriverInfo {
        GlobalPDriverInfo() : nameLength(0) {}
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
    // as JPEG memory requirements. I can't find this documented anywhere.
    bool m_countingPass;
    UserRectangle* counting_nextrect;

    /* mjs fudge */
    uint8_t pdriver_dp_max_mem_buff[32];

    /* Escape handling */
    EscapeState m_escapeState;

    FontPaintState& fontPaint() { return m_fontPaint; }
    const FontPaintState& fontPaint() const { return m_fontPaint; }

private:

    JobManager m_jobManager;
};

// Include from the implementation's directory.
#include "GlobalWS.h"

#endif
