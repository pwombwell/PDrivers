#ifndef PDRIVERDP_JOBWS_H
#define PDRIVERDP_JOBWS_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "Common/ColTrans.h"
#include "Core/Job.h"

#include "PDumper.h"

/* PDriverDP.JobWS -> C */

#ifndef max_passes
/* Must match the assembler build configuration. */
#define max_passes 4u
#endif

class PDriverWS;
class PDumper;

class DpBufferSprite
{
public:
    DpBufferSprite() {
        reset();
    }

    void reset() {
        m_name[0] = '\0';
        for (uint32_t i = 1; i < sizeof(m_name); ++i)
            m_name[i] = '\0';
    }

    bool hasName() const { return m_name[0] != '\0'; }

    const char* name() const { return m_name; }
    char* nameBuffer() { return m_name; }

    void copyFrom(const DpBufferSprite& other) {
        memcpy(m_name, other.m_name, sizeof(m_name));
    }

    Sprite::Selector selector(Sprite::Area* area) const {
        if (area == nullptr)
            return Sprite::Selector(m_name);

        return Sprite::Selector(area, m_name);
    }

private:
    char m_name[13];
};

enum {
    DpJobStringBytes = 244,
    DpJobFontCoordBlockBytes = (4 * 4) + (4 * 4),
    DpJobPathWords = (3 * 3 + 5 * 7 + 1 * 1),
    DashEntries = 64 + 2,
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

    StripType stripType() const { return StripType(m_stripType); }
    uint8_t outputBpp() const { return m_outputBpp; }
    uint8_t noPasses() const { return m_noPasses; }
    uint8_t dumpDepth() const { return m_dumpDepth; }
    uint8_t pass() const { return m_pass; }

    const uint8_t* configBytes() const { return &m_dumpDepth; }
    uint8_t* configBytes() { return &m_dumpDepth; }

    uint32_t& pdumperWord() { return m_pdumperWord; }
    PDumper* pdumperPointer() const { return m_pdumperPointer; }
    uint32_t pdumperNumber() const { return m_pdumperNumber; }
    uint32_t leftMargin() const { return m_leftMargin; }
    void setLeftMargin(uint32_t value) { m_leftMargin = value; }
    void setPass(uint8_t value) { m_pass = value; }

private:
    uint8_t  m_dumpDepth;
    uint8_t  m_interlace;
    uint8_t  m_xInterlace;
    uint8_t  m_passesPerLine;
    uint8_t  m_stripType;  // StripType enum, but 8 bits.
    uint8_t  m_outputBpp;
    uint8_t  m_noPasses;
    uint8_t  m_pass;

    uint32_t m_pdumperWord;

    uint8_t  m_strings[DpJobStringBytes];
    uint32_t m_configureWord;
    PDumper* m_pdumperPointer;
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
        , m_currentRect(nullptr)
        , m_hToneAlign(0)
        , m_savedPIgnore(0)
        , m_bufferMarked(false)
    {
        m_savedVduState.unset();
        m_dumpPassImageCount = 0;
        for (uint32_t i = 0; i < max_passes + 1; ++i)
            m_dumpPassImages[i] = nullptr;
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

    DpBufferSprite& lineBuffer(uint32_t index) { return m_lineBuffer[index]; }
    const DpBufferSprite& lineBuffer(uint32_t index) const { return m_lineBuffer[index]; }
    DpBufferSprite*& currentBuffer() { return m_currentBuffer; }
    DpBufferSprite& rotationBuffer() { return m_rotationBuffer; }
    const DpBufferSprite& rotationBuffer() const { return m_rotationBuffer; }
    uint8_t** dumpPassImages() { return m_dumpPassImages; }
    uint32_t dumpPassImageCount() const { return m_dumpPassImageCount; }
    void setDumpPassImageCount(uint32_t value) { m_dumpPassImageCount = value; }

    Sprite::VDUContext& savedVduState() { return m_savedVduState; }
    Sprite::VDUSaveArea*& vduSaveArea() { return m_vduSaveArea; }

    UserRectangle* currentRect() const { return m_currentRect; }
    UserRectangle*& currentRectRef() { return m_currentRect; }

    uint32_t currentXScale() const { return m_currentXScale.raw(); }
    uint32_t currentYScale() const { return m_currentYScale.raw(); }
    Base::Fixed<16> currentXScaleNEW() const { return m_currentXScale; }
    Base::Fixed<16> currentYScaleNEW() const { return m_currentYScale; }

    uint32_t currentXOffset() const { return m_currentOffset.dx.raw(); }
    uint32_t currentYOffset() const { return m_currentOffset.dy.raw(); }

    Offset<Draw::Unit> currentOffset() const { return m_currentOffset; }

    Size<OS::Unit> clipSize() const { return m_clipSize; }

    uint8_t rotationId() const { return m_rotationId; }
    uint32_t totalHeight() const { return m_totalHeight; }
    uint32_t currentLine() const { return m_currentLine; }
    uint32_t topMargin() const { return m_topMargin; }
    uint32_t lineLength() const { return m_lineLength; }
    uint32_t sprHeadSize() const { return m_sprHeadSize; }
    uint32_t sprBlockSize() const { return m_sprBlockSize; }
    bool bufferMarked() const { return m_bufferMarked; }

    Rect<OS::Millipoint>& printArea() { return m_printArea; }
    const Rect<OS::Millipoint>& printArea() const { return m_printArea; }

    void setRotationId(uint8_t value) { m_rotationId = value; }
    void setClipSize(Size<OS::Unit> size) {
        m_clipSize = size;
    }
    void setCurrentScale(int32_t xScale, int32_t yScale)
    {
        m_currentXScale.fromInt(xScale);
        m_currentYScale.fromInt(yScale);
    }
    void setCurrentOffset(int32_t xOffset, int32_t yOffset) {
        m_currentOffset.dx.fromRaw(xOffset);
        m_currentOffset.dy.fromRaw(yOffset);
    }
    void setTotalHeight(uint32_t value) { m_totalHeight = value; }
    void setCurrentLine(int32_t value) { m_currentLine = (uint32_t)value; }
    void setTopMargin(uint32_t value) { m_topMargin = value; }
    void setLineLength(uint32_t value) { m_lineLength = value; }
    void setSprHeadSize(uint32_t value) { m_sprHeadSize = value; }
    void setSprBlockSize(uint32_t value) { m_sprBlockSize = value; }
    void setBufferMarked(bool value) { m_bufferMarked = value; }

private:
    uint8_t                 m_rotationId;

    uint32_t                m_sprHeadSize;
    uint32_t                m_sprBlockSize;

    Rect<OS::Millipoint>    m_printArea;
    uint32_t                m_lineLength; // pixels

    uint8_t                 m_halftoneX;
    uint8_t                 m_halftoneY;
    uint8_t                 m_halftoneCells;
    uint8_t                 m_hToneAlign;

    uint32_t                m_sAreaChange;
    Sprite::Area*           m_spriteArea;

    DpBufferSprite          m_lineBuffer[max_passes + 2];
    DpBufferSprite*         m_currentBuffer;
    DpBufferSprite          m_rotationBuffer;
    uint8_t*                m_dumpPassImages[max_passes + 1];
    uint32_t                m_dumpPassImageCount;

    Size<OS::Unit>          m_clipSize;

    Sprite::VDUContext      m_savedVduState;
    Sprite::VDUSaveArea*    m_vduSaveArea;
    UserRectangle*          m_currentRect;
    uint32_t                m_totalHeight;
    uint32_t                m_currentLine;
    uint32_t                m_topMargin;

    Base::Fixed<16>         m_currentXScale;
    Base::Fixed<16>         m_currentYScale;

    Offset<Draw::Unit>      m_currentOffset;

    uint32_t                m_stepAlong;
    uint8_t                 m_hThorPos;
    uint8_t                 m_hThorPosc;
    uint8_t                 m_stashPass;
    uint8_t                 m_savedPIgnore;
    bool                    m_bufferMarked;
};

class DpPlotWorkspace
{
public:
    DpPlotWorkspace() { u.d.m_dashStyle = nullptr; }

    Draw::Path path() { return Draw::Path(u.d.m_path); }
    uint8_t* fontChunkBuffer() { return u.fontChunkData; }
    uint32_t fontChunkBufferBytes() const { return sizeof(u); }

    ColourTrans::Block& colourTransBlock() { return u.colourTrans; }

    uint32_t* spriteScaleWords() { return (uint32_t *)(void *)m_spriteScale; }

    const Draw::DashPattern& dashPattern() { return u.d.m_dashPattern; }
    Draw::Unit* dashPatternElements() { return &u.d.m_dashPattern.m_element[0]; }
    const Draw::DashPattern* dashStyle() const { return u.d.m_dashStyle; }

    void setDashStyle(const Draw::DashPattern* dashStyle) {
       u.d.m_dashStyle = dashStyle;
    }

    void clearDashStyle() { u.d.m_dashStyle = nullptr; }

private:
    // FIXME: Union of Draw:: stuff, and Font and Sprite.
    union {
        struct {
            Draw::PathComponent m_path[DpJobPathWords];
            Draw::SizedDashPattern<DashEntries> m_dashPattern;
            const Draw::DashPattern* m_dashStyle;
        } d;
        uint8_t fontChunkData[DpJobPathWords*4];
        ColourTrans::Block colourTrans;
    } u;
    uint8_t  m_spriteScale[4 * DpJobSpriteScaleWords];
};

struct JobWS : public CoreJobWS
{
    JobWS()
        : m_ws(nullptr)
    {
    }

    void setWorkspace(PDriverWS& ws) { m_ws = &ws; }
    PDriverWS& workspace() const { return *m_ws; }

    PDriverWS*       m_ws;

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
    uint8_t          m_stashedPassthrough;

    /* ColourTrans 32K table (4 words). */
    ColourTransBlock32K colourTrans32K; // ours are three... What's the extra for?
    StripType           colourTrans32K_4;

    DpJobConfig& config() { return m_config; }
    DpOutputState& output() { return m_output; }
    DpPlotWorkspace& plot() { return m_plot; }
    const DpJobConfig& config() const { return m_config; }
    const DpOutputState& output() const { return m_output; }
    const DpPlotWorkspace& plot() const { return m_plot; }
    int32_t* fontCoordBlockWords() { return (int32_t *)(void *)m_fontCoordBlock; }
    uint8_t* slavedFonts() { return m_slavedFonts; }
    int32_t* prevFontScaleWords() { return (int32_t *)(void *)m_prevFontScale; }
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
