#ifndef COMMON_FONTCOLOURS_H
#define COMMON_FONTCOLOURS_H

#include <stdint.h>

enum FontColourFlags
{
    FontColourFlag_BackgroundUsesGCOL = 1u,
    FontColourFlag_ForegroundUsesGCOL = 2u
};

class FontColourState
{
public:
    FontColourState()
        : m_flags(0)
        , m_backgroundRGB(0)
        , m_foregroundRGB(0)
        , m_backgroundGCOL(0)
        , m_foregroundGCOL(0)
        , m_foregroundOffset(0)
    {
    }

    bool backgroundUsesGCOL() const {
        return (m_flags & FontColourFlag_BackgroundUsesGCOL) != 0;
    }

    bool foregroundUsesGCOL() const {
        return (m_flags & FontColourFlag_ForegroundUsesGCOL) != 0;
    }

    void setBackgroundGCOL(uint32_t gcol) {
        m_flags |= FontColourFlag_BackgroundUsesGCOL;
        m_backgroundGCOL = gcol;
    }

    void setForegroundGCOL(uint32_t gcol) {
        m_flags |= FontColourFlag_ForegroundUsesGCOL;
        m_foregroundGCOL = gcol;
    }

    void setBackgroundRGB(uint32_t bbGGRR00) {
        m_flags &= ~FontColourFlag_BackgroundUsesGCOL;
        m_backgroundRGB = bbGGRR00;
    }

    void setForegroundRGB(uint32_t bbGGRR00) {
        m_flags &= ~FontColourFlag_ForegroundUsesGCOL;
        m_foregroundRGB = bbGGRR00;
    }

    void setForegroundOffset(int32_t offset) {
        m_foregroundOffset = offset;
    }

    uint32_t backgroundRGB() const {
        return m_backgroundRGB;
    }

    uint32_t foregroundRGB() const {
        return m_foregroundRGB;
    }

    uint32_t backgroundGCOL() const {
        return m_backgroundGCOL;
    }

    uint32_t foregroundGCOL() const {
        return m_foregroundGCOL;
    }

    uint32_t foregroundGCOLWithOffset() const {
        return m_foregroundGCOL + (uint32_t)m_foregroundOffset;
    }

private:
    uint32_t m_flags;
    uint32_t m_backgroundRGB;
    uint32_t m_foregroundRGB;
    uint32_t m_backgroundGCOL;
    uint32_t m_foregroundGCOL;
    int32_t  m_foregroundOffset;
};

class FontColourContext
{
public:
    FontColourState& current() {
        return m_current;
    }

    const FontColourState& current() const {
        return m_current;
    }

    void save() {
        m_saved = m_current;
    }

    // `font_restorecolours`
    void restore() {
        m_current = m_saved;
    }

private:
    FontColourState m_current;
    FontColourState m_saved;
};

#endif
