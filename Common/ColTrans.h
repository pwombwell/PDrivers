#ifndef COMMON_COLTRANS_H
#define COMMON_COLTRANS_H
#pragma once

#include "RLib/ColourTrans.h"
#include "RLib/Geometry/Size.h"
#include "RLib/Geometry/Rect.h"
#include "RLib/OS/Sprite.h"
#include "RLibX/Sprite.h"


class PDriverVWorkspace;

struct SpriteState {
    Geometry::Size<int32_t> clip;    // Origin part stored in workspace - could move here?
    Sprite::Info info;

    const Sprite::Palette palette; // Used in preference to colourtrans table.
    const ColourTrans::Block* table; // Only used if palette == nullptr.
};

// Fake a 3-word ColourTrans 32K block. This is for internal use only
// (obviously printer drivers count as internal use).
//
// From the ColourTrans source code:
//     12 byte output buffer for {"32K.", table pointer, "32K."}
//                            or {"32K+", table pointer, "32K+"}
struct ColourTransBlock32K : ColourTrans::Block {
    ColourTransBlock32K() : m_anchor(nullptr) {
        init();
    }

    // Constructor for allowing deeply-nested code paths access to this.
    ColourTransBlock32K(ColourTransBlock32K*& anchor) : m_anchor(&anchor) {
        init();
        *m_anchor = this;
    }
    ~ColourTransBlock32K();

    // start of a sprite_put op. Really should never be zero.
    void init() { m_ptr = nullptr; }

    // 32K case.
    bool init32K(uint32_t numColours);

    MyError makeColourTable(OS::Mode mode);

    uint8_t* entries() const { return m_entries; }

    void free();

private:
    // 32K+ case.
    bool init32KPlus(uint32_t numColours, uint32_t modeFlags, uint32_t log2bpp);

private:
    uint8_t* m_entries; // Easy access to colour data, skipping any header.

    ColourTransBlock32K** m_anchor;
};

MyError sprite_checkR5bit4(const Sprite::Selector& sprite,
                           Sprite::PlotAction plotAction,
                           Sprite::Palette& palettePtr);

#if Medusa
uint32_t sprite_map565(uint32_t value, int rgb);
uint32_t sprite_map444(uint32_t value, int rgb);
uint32_t sprite_map555(uint32_t value, int rgb);
#endif

#endif
