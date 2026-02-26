#ifndef PDRIVERPS_GLOBALWS_H
#define PDRIVERPS_GLOBALWS_H

#include <stdint.h>

#include "PDriverPS.h"
#include "Core/Workspace.h"

/* PDriverPS.GlobalWS -> C */

/* Fallback sprite header sizes if not supplied by target headers. */
#ifndef SpriteAreaCBsize
#define SpriteAreaCBsize 16u
#endif
#ifndef SpriteCBsize
#define SpriteCBsize 44u
#endif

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

typedef struct PDriverPSGlobalWorkspace {
    /* Core global workspace is embedded at the start. */
    CoreGlobalWorkspace core;

    uint8_t expansionbuffer[256];

    /* Temporary workspace (overlaid for sprites, JPEGs, fonts, VDU 5). */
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
    uint32_t spritemskaddress;
    uint32_t colourtrans32K[3];
#endif

    /* Temporary sprite area. */
    uint32_t sprarea[SpriteAreaCBsize/4];

#if Medusa
    uint8_t sprarea_data[SpriteCBsize + 64 * (256 / 8)];
    uint8_t sprarea_mskdata[SpriteCBsize + 64 * (256 / 8)];
#else
    uint8_t sprarea_data[SpriteCBsize + 2 * 64 * (256 / 8)];
#endif

    /* Bounds for the position of each colour in current sprite chunk. */
    uint32_t colourbounds[0x101];
} PDriverPSGlobalWorkspace;

#endif
