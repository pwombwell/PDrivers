#ifndef PDRIVERPDF_GLOBALWS_H
#define PDRIVERPDF_GLOBALWS_H

#include <stdint.h>

#include "PDriverPDF.h"
#include "Common/Ascii85.h"
#include "Core/Workspace.h"

#include "Core/ColTrans.h"
#include "RLib/Sprite.h"

/* PDriverPDF.GlobalWS -> C */

#if PSSprRLEncode
#ifndef PSSprRLMaxStr
#define PSSprRLMaxStr 128u
#endif
#endif

class ColourTransBlock32K;

class PDriverWS : public CoreWS
{
public:
    char expansionbuffer[256];

    /* Temporary workspace (overlaid for sprites, JPEGs, fonts, VDU 5). */
    union {
        struct {
            // The use of this temporary workspace during sprite plotting.
            Sprite::Header* spriteaddress;
            OSSpriteOp::VDUContext oldspritestate;
            uint8_t sprpassthrough;
#if PSSprRLEncode
            uint8_t sprstringlen;
            uint8_t sprlastbyte;
            uint32_t sprrepeatcount;
            uint8_t sprstring[PSSprRLMaxStr];
#endif
            uint32_t spritelog2bpp; // was overlaid with oldspritestate, but pfft.
#if 0
#if PSSprRLEncode
        static_assert(sizeof(spritePlotting >= 7*4+PSSprRLMaxStr));
#else
        static_assert(sizeof(spritePlotting >= 5*4+1));
#endif
#endif
        } spritePlotting;

        struct {
            Sprite::Area* jpeg_buffer_sprite;
            OSSpriteOp::VDUContext jpeg_buffersp_save;
            uint32_t jpeg_trans_xdpi;
            uint32_t jpeg_trans_ydpi;
        } jpegPlotting;

        struct {
#if !PSTextSpeedUps
            uint32_t currentPSfont;
#endif

            uint32_t pendingrubout_rgb;
            uint32_t pendingrubout_left;
            uint32_t enumeration_buf[3];

        } fontPlotting;

        struct {
            char chardefnblock[9];
        } vdu5Plotting;
    } globaltempws;

    /* Global setting of whether to add CTRL-D to end of output. */
    uint8_t globalusectrld;
    uint8_t globalverbose;
    uint8_t globalaccents;
    uint8_t globallevel2;

    uint8_t bputNbuff;

    /* bput and ASCII85 line buffers are overlaid. */
    union {
        BPutBuffer bputBuffer;
        Ascii85LineBuffer ascii85LineBuffer;
    } buffers;

#if Medusa
    ColourTransBlock32K* m_colourTransAnchor; // To determine if it's our lookup table.
#endif

    /* Temporary sprite area. */
    struct {
        Sprite::Area header;

#if Medusa
        // Space for two unmasked sprites, each
        // 64 rows x 256 bits, plus their sprite headers.
        Sprite::Header data;
        uint8_t dataArray[64 * (256 / 8)];
        Sprite::Header mskdata;
        uint8_t mskdataArray[64 * (256 / 8)];
#else
        // Space for sprite data and mask, each
        // 64 rows by 256 bits, plus sprite header.
        Sprite::Header data;
        uint8_t dataArray[2 * 64 * (256 / 8)];
#endif
    } sprarea;

    // An array containing bounds for the position of each colour in the current
    // sprite chunk, used to cut down the amount of output produced. The data
    // concerned is squashed into a word per possible colour, the four bytes of
    // the word containing the left, bottom, right and top bounds in most to
    // least significant order.
    uint32_t colourbounds[0x101];
};

#endif
