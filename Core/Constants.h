#ifndef CORE_CONSTANTS_H
#define CORE_CONSTANTS_H

/* Core.Constants -> C */

#define TopBit 0x80000000u

#define BigNum 0x02000000u

/* Values for the 'disabled' flags. */
#define disabled_vdu (1u << 0)
#define disabled_colour (1u << 1)
#define disabled_nopage (1u << 2)
#define disabled_nullclip (1u << 3)

/* Values for the 'intercepting' and 'shouldintercept' flags. */
enum Intercept {
    Intercept_Wrch      = 1u<<0,
    Intercept_ColTrans  = 1u<<1,
    Intercept_Draw      = 1u<<2,
    Intercept_Sprite    = 1u<<3,
    Intercept_Byte      = 1u<<4,
    Intercept_Font      = 1u<<5,
    Intercept_JPEG      = 1u<<6,
    Intercept_All       = (1u<<7)-1
};

/* Values for the 'passthrough' flags. */
enum Passthrough /* : uint8_t */ {
    Passthrough_Wrch        = Intercept_Wrch,
    Passthrough_ColTrans    = Intercept_ColTrans,
    Passthrough_Draw        = Intercept_Draw,
    Passthrough_Sprite      = Intercept_Sprite,
    Passthrough_Byte        = Intercept_Byte
};

/* Flags used by Font_Paint. */
#define fontpaintflag_justify (1u << 0)
#define fontpaintflag_rubout (1u << 1)
#define fontpaintflag_mpoint (1u << 4)
#define fontpaintflag_coordsblk (1u << 5)
#define fontpaintflag_matrix (1u << 6)
#define fontpaintflag_length (1u << 7)
#define fontpaintflag_usehandle (1u << 8)
#define fontpaintflag_kern (1u << 9)
#define fontpaintflag_reversed (1u << 10)
#define fontpaintflag_blended (1u << 11)
#define fontpaintflag_16bit (1u << 12)
#define fontpaintflag_32bit (1u << 13)
#define fontpaintflag_blendsupr (1u << 14)

/* Flags used by Font_ScanString. */
#define fontscanflag_findcaret (1u << 17)
#define fontscanflag_rtnbbox (1u << 18)
#define fontscanflag_rtnmatrix (1u << 19)
#define fontscanflag_rtnsplit (1u << 20)

/* Flags used by ColourTrans_SelectTable. */
#define selecttableflag_AbsoluteSprite (1u << 0)
#define selecttableflag_UseCurrent (1u << 1)

/* Buffer sizes. */
#define errorbufferlen 256u
#define globalerrorbufferlen 256u
#define textbufferlen 256u

/* VDU variable numbers used by OS_ReadModeVariable/OS_ReadVduVariables. */
#define VduExt_ModeFlags 0u
#define VduExt_ScrRCol 1u
#define VduExt_ScrBRow 2u
#define VduExt_NColour 3u
#define VduExt_XEigFactor 4u
#define VduExt_YEigFactor 5u
#define VduExt_LineLength 6u
#define VduExt_ScreenSize 7u
#define VduExt_YShiftSize 8u
#define VduExt_Log2BPP 9u
#define VduExt_Log2BPC 10u
#define VduExt_XWindLimit 11u
#define VduExt_YWindLimit 12u
#define VduExt_MinScreenBanks 13u
#define VduExt_GWLCol 128u
#define VduExt_GWBRow 129u
#define VduExt_GWRCol 130u
#define VduExt_GWTRow 131u
#define VduExt_TWLCol 132u
#define VduExt_TWBRow 133u
#define VduExt_TWRCol 134u
#define VduExt_TWTRow 135u
#define VduExt_OrgX 136u
#define VduExt_OrgY 137u
#define VduExt_GCsX 138u
#define VduExt_GCsY 139u
#define VduExt_OlderCsX 140u
#define VduExt_OlderCsY 141u
#define VduExt_OldCsX 142u
#define VduExt_OldCsY 143u
#define VduExt_GCsIX 144u
#define VduExt_GCsIY 145u
#define VduExt_NewPtX 146u
#define VduExt_NewPtY 147u
#define VduExt_ScreenStart 148u
#define VduExt_DisplayStart 149u
#define VduExt_TotalScreenSize 150u
#define VduExt_GPLFMD 151u
#define VduExt_GPLBMD 152u
#define VduExt_GFCOL 153u
#define VduExt_GBCOL 154u
#define VduExt_TForeCol 155u
#define VduExt_TBackCol 156u
#define VduExt_GFTint 157u
#define VduExt_GBTint 158u
#define VduExt_TFTint 159u
#define VduExt_TBTint 160u
#define VduExt_MaxMode 161u
#define VduExt_GCharSizeX 162u
#define VduExt_GCharSizeY 163u
#define VduExt_GCharSpaceX 164u
#define VduExt_GCharSpaceY 165u
#define VduExt_HLineAddr 166u
#define VduExt_TCharSizeX 167u
#define VduExt_TCharSizeY 168u
#define VduExt_TCharSpaceX 169u
#define VduExt_TCharSpaceY 170u
#define VduExt_GcolOraEorAddr 171u
#define VduExt_VIDCClockSpeed 172u
#define VduExt_PixelRate 173u
#define VduExt_BorderL 174u
#define VduExt_BorderB 175u
#define VduExt_BorderR 176u
#define VduExt_BorderT 177u
#define VduExt_LeftBorderSize VduExt_BorderL
#define VduExt_BottomBorderSize VduExt_BorderB
#define VduExt_RightBorderSize VduExt_BorderR
#define VduExt_TopBorderSize VduExt_BorderT
#define VduExt_CurrentGraphicsVDriver 192u
#define VduExt_WindowWidth 256u
#define VduExt_WindowHeight 257u

/* Bits in ModeFlags (Hdr:VduExt). */
#define ModeFlag_NonGraphic (1u << 0)
#define ModeFlag_Teletext (1u << 1)
#define ModeFlag_GapMode (1u << 2)
#define ModeFlag_BBCGapMode (1u << 3)
#define ModeFlag_HiResMono (1u << 4)
#define ModeFlag_DoubleVertical (1u << 5)
#define ModeFlag_HardScrollDisabled (1u << 6)
#define ModeFlag_FullPalette (1u << 7)
#define ModeFlag_64k ModeFlag_FullPalette
#define ModeFlag_InterlacedMode (1u << 8)
#define ModeFlag_GreyscalePalette (1u << 9)
#define ModeFlag_ChromaSubsampleMode ModeFlag_GreyscalePalette
#define ModeFlag_DataFormat_Mask (0xFu << 12)
#define ModeFlag_DataFormatFamily_Mask (3u << 12)
#define ModeFlag_DataFormatFamily_RGB (0u << 12)
#define ModeFlag_DataFormatFamily_Misc (1u << 12)
#define ModeFlag_DataFormatFamily_YCbCr (2u << 12)
#define ModeFlag_DataFormatSub_Mask (0xCu << 12)
#define ModeFlag_DataFormatSub_RGB (4u << 12)
#define ModeFlag_DataFormatSub_Alpha (8u << 12)
#define ModeFlag_DataFormatSub_Video (4u << 12)
#define ModeFlag_DataFormatSub_709 (8u << 12)
#define ModeFlag_Transform_Mask (7u << 16)
#define ModeFlag_Transform_Rotate90 (1u << 16)
#define ModeFlag_Transform_Rotate180 (2u << 16)
#define ModeFlag_Transform_VFlip (4u << 16)

/* Printer-specific constants should be supplied by driver-specific headers. */

#endif
