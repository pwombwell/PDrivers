#ifndef PDRIVERPS_GLOBALWS_H
#define PDRIVERPS_GLOBALWS_H

#include <stdint.h>

#include "PDriverPS.h"
#include "PDriverV/GlobalWS.h"
#include "Core/Workspace.h"

/* PDriverPS.GlobalWS -> C */

#if PSSprRLEncode
#ifndef PSSprRLMaxStr
#define PSSprRLMaxStr 128u
#endif
#define PSDRIVERPS_GLOBALTEMPWS_SIZE ((7u + ((PSSprRLMaxStr + 3u) >> 2)) * 4u)
#else
#define PSDRIVERPS_GLOBALTEMPWS_SIZE (6u * 4u)
#endif

/* Offsets within globaltempws (byte offsets). */
#define spriteaddress 0
#define oldspritestate 4
#define sprpassthrough 20
#if PSSprRLEncode
#define sprstringlen 21
#define sprlastbyte 22
#define sprrepeatcount 24
#define sprstring 28
#endif
#define spritelog2bpp 4

#define jpeg_buffer_sprite 0
#define jpeg_buffersp_save 4
#define jpeg_trans_xdpi 4
#define jpeg_trans_ydpi 8

#if !PSTextSpeedUps
#define currentPSfont 0
#endif

#define pendingrubout_rgb 4
#define pendingrubout_left 8
#define enumeration_buf 12

#define chardefnblock 0

typedef struct PDriverPSGlobalWorkspace : public PDriverVWorkspace
{
    /* Core global workspace is embedded at the start. */
    CoreGlobalWorkspace core;

    uint8_t expansionbuffer[256];

    /* Temporary workspace (overlaid for sprites, JPEGs, fonts, VDU 5). */
    // Should be a union!
    uint8_t globaltempws[PSDRIVERPS_GLOBALTEMPWS_SIZE];

    /* Global setting of whether to add CTRL-D to end of output. */
    uint8_t globalusectrld;
    uint8_t globalverbose;
    uint8_t globalaccents;
    uint8_t globallevel2;

    /* ASCII85 encoding workspace (Level 2). */
    uint32_t a85pending;
    uint8_t a85Npending;
    uint8_t a85Ncolumns;
    uint8_t bputNbuff;
    uint8_t a85linebuffer[93];

#if Medusa
    Sprite::Header* spritemskaddress;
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
        SpriteOp::Header data;
        uint8_t dataArray[2 * 64 * (256 / 8)];
#endif
    } sprarea;

    /* Bounds for the position of each colour in current sprite chunk. */
    uint32_t colourbounds[0x101];
} PDriverPSGlobalWorkspace;

#endif
