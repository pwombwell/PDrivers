#ifndef PDRIVERDP_JOBWS_H
#define PDRIVERDP_JOBWS_H

#include <stddef.h>
#include <stdint.h>

#include "Common/ColTrans.h"
#include "Core/Job.h"

/* PDriverDP.JobWS -> C */

#ifndef max_passes
/* Must match the assembler build configuration. */
#define max_passes 0u
#endif

class PDriverWS;

enum {
    DpJobStringBytes = 244,
    DpJobPrintAreaWordCount = 4,
    DpJobFontCoordBlockBytes = (4 * 4) + (4 * 4),
    DpJobDrawMatrixWords = 6,
    DpJobPathWords = (3 * 3 + 5 * 7 + 1 * 1),
    DpJobDashPatternWords = 64 + 2,
    DpJobSpriteScaleWords = 8,
    DpJobSlavedFontBytes = 256,
    DpJobPrevFontScaleBytes = 8,
    DpJobFontTranslationBytes = 8
};

class DpJobConfig
{
public:
    DpJobConfig() : m_pdumperWord(0) { }

    void copyFrom(const PDriverWS& ws);

    uint8_t stripType() const { return m_stripType; }
    uint8_t outputBpp() const { return m_outputBpp; }
    uint8_t noPasses() const { return m_noPasses; }

    const uint8_t* configBytes() const { return &m_dumpDepth; }
    uint8_t* configBytes() { return &m_dumpDepth; }

    uint32_t& pdumperWord() { return m_pdumperWord; }
    uint32_t pdumperPointer() const { return m_pdumperPointer; }
    uint32_t pdumperNumber() const { return m_pdumperNumber; }

private:
    uint8_t  m_dumpDepth;
    uint8_t  m_interlace;
    uint8_t  m_xInterlace;
    uint8_t  m_passesPerLine;
    uint8_t  m_stripType;
    uint8_t  m_outputBpp;
    uint8_t  m_noPasses;
    uint8_t  m_pass;

    uint32_t m_pdumperWord;

    uint8_t  m_strings[DpJobStringBytes];
    uint32_t m_configureWord;
    uint32_t m_pdumperPointer;
    uint32_t m_pdumperNumber;

    uint32_t m_leftMargin;
};

class DpOutputState
{
public:
    DpOutputState()
        : m_sAreaChange(0)
        , m_spriteArea((Sprite::Area*)-1)
        , m_currentBuffer(nullptr)
        , m_vduSaveArea(nullptr)
        , m_currentRect(0)
        , m_hToneAlign(0)
        , m_savedPIgnore(0)
    {
        m_savedVduState.unset();
    }

    uint8_t halftoneX() const { return m_halftoneX; }
    uint8_t halftoneY() const { return m_halftoneY; }
    void setHalftoneX(uint8_t value) { m_halftoneX = value; }
    void setHalftoneY(uint8_t value) { m_halftoneY = value; }

    uint32_t halftoneWord() const
    {
        return (uint32_t)m_halftoneX |
               ((uint32_t)m_halftoneY << 8) |
               ((uint32_t)m_halftoneCells << 16) |
               ((uint32_t)m_hToneAlign << 24);
    }

    uint8_t savedPrinterIgnore() const { return m_savedPIgnore; }
    void setSavedPrinterIgnore(uint8_t value) { m_savedPIgnore = value; }

    uint32_t& sAreaChange() { return m_sAreaChange; }

    Sprite::Area* spriteArea() const { return m_spriteArea; }
    Sprite::Area*& spriteAreaRef() { return m_spriteArea; }
    void markSpriteAreaUnavailable() { m_spriteArea = (Sprite::Area*)-1; }
    bool hasSpriteAreaSelection() const { return (intptr_t)m_spriteArea != -1; }
    bool ownsSpriteAreaAllocation() const { return (intptr_t)m_spriteArea > 0; }

    Sprite::Id& lineBuffer(uint32_t index) { return m_lineBuffer[index]; }
    Sprite::Id*& currentBuffer() { return m_currentBuffer; }
    Sprite::Id& rotationBuffer() { return m_rotationBuffer; }

    OSSpriteOp::VDUContext& savedVduState() { return m_savedVduState; }
    OSSpriteOp::SaveArea*& vduSaveArea() { return m_vduSaveArea; }

    uint32_t& currentRect() { return m_currentRect; }

    uint32_t currentXScale() const { return m_currentXScale; }
    uint32_t currentYScale() const { return m_currentYScale; }
    uint32_t currentXOffset() const { return m_currentXOffset; }
    uint32_t currentYOffset() const { return m_currentYOffset; }

private:
    uint8_t                 m_rotationId;
    uint8_t                 m_padRotation[3];

    uint32_t                m_sprHeadSize;
    uint32_t                m_sprBlockSize;

    uint32_t                m_printArea[DpJobPrintAreaWordCount];
    uint32_t                m_lineLength;

    uint8_t                 m_halftoneX;
    uint8_t                 m_halftoneY;
    uint8_t                 m_halftoneCells;
    uint8_t                 m_hToneAlign;

    uint32_t                m_sAreaChange;
    Sprite::Area*           m_spriteArea;

    Sprite::Id              m_lineBuffer[max_passes + 2];
    Sprite::Id*             m_currentBuffer;
    Sprite::Id              m_rotationBuffer;

    uint32_t                m_clipWidth;
    OSSpriteOp::VDUContext  m_savedVduState;
    uint32_t                m_clipHeight;
    OSSpriteOp::SaveArea*   m_vduSaveArea;
    uint32_t                m_currentRect;
    uint32_t                m_totalHeight;
    uint32_t                m_currentLine;
    uint32_t                m_topMargin;
    uint32_t                m_currentXScale;
    uint32_t                m_currentYScale;
    uint32_t                m_currentXOffset;
    uint32_t                m_currentYOffset;

    uint32_t                m_stepAlong;
    uint8_t                 m_hThorPos;
    uint8_t                 m_hThorPosc;
    uint8_t                 m_stashPass;
    uint8_t                 m_savedPIgnore;
};

class DpPlotWorkspace
{
public:
    DpPlotWorkspace() : m_dashStyle(0) { }

    int32_t* drawMatrixWords() { return (int32_t *)(void *)m_drawMatrix; }
    int32_t* pathWords() { return (int32_t *)(void *)m_path; }

    uint8_t* dashPatternBytes() { return m_dashPattern; }
    uint32_t* dashPatternWords() { return (uint32_t *)(void *)m_dashPattern; }

    const uint32_t* dashStyle() const
    {
        return (m_dashStyle != 0)
            ? (const uint32_t *)(uintptr_t)m_dashStyle
            : nullptr;
    }

    void setDashStyle(const uint32_t* dashStyle)
    {
        m_dashStyle = (uint32_t)(uintptr_t)dashStyle;
    }

    void clearDashStyle() { m_dashStyle = 0; }

private:
    uint32_t m_drawMatrix[DpJobDrawMatrixWords];
    uint8_t  m_path[4 * DpJobPathWords];
    uint8_t  m_dashPattern[4 * DpJobDashPatternWords];
    uint32_t m_dashStyle;
    uint8_t  m_spriteScale[4 * DpJobSpriteScaleWords];
};

struct JobWS
{
    /* Core job workspace is embedded at the start. */
    CoreJobWS        core;
    DpJobConfig      m_config;
    DpOutputState    m_output;

    /* Font coordinate block used at paint time. */
    uint8_t          m_fontCoordBlock[DpJobFontCoordBlockBytes];
    DpPlotWorkspace  m_plot;

    /* Font handling workspace. */
    uint8_t          m_slavedFonts[DpJobSlavedFontBytes];
    uint8_t          m_prevFontScale[DpJobPrevFontScaleBytes];
    uint8_t          m_fontTranslation[DpJobFontTranslationBytes];

    uint32_t         m_fontFG;
    uint32_t         m_fontBG;
    uint8_t          m_fontFgGcol;
    uint8_t          m_fontColourOffset;
    uint8_t          m_bufferMarked;
    uint8_t          m_padFontFlags;

    /* ColourTrans 32K table (4 words). */
    ColourTransBlock32K colourTrans32K; // ours are three... What's the extra for?
    uint32_t            colourTrans32K_4;

    DpJobConfig& config() { return m_config; }
    DpOutputState& output() { return m_output; }
    DpPlotWorkspace& plot() { return m_plot; }
    const DpJobConfig& config() const { return m_config; }
    const DpOutputState& output() const { return m_output; }
    const DpPlotWorkspace& plot() const { return m_plot; }
};

inline JobWS& toJobWS(CoreJobWS& coreJobWS)
{
    return (JobWS&)coreJobWS;
}

inline const JobWS& toJobWS(const CoreJobWS& coreJobWS)
{
    return (const JobWS&)coreJobWS;
}

#endif
