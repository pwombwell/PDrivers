#include "kernel.h" // for XColourTrans_GenerateTable...

#include "PDriver.h"
#include "ColTrans.h"

#include "Constants.h"
#include "Error.h"
#include "Job.h"
#include "MsgCode.h"
#include "OS.h"
#include "Workspace.h"


/* Printer-specific helpers. */
extern uint8_t colour_rgbtopixval(CoreWS *core_ws,
                                  uint32_t bbGGRR00);
extern void colour_rgbtopixvalwide(CoreWS *core_ws,
                                   uint32_t bbGGRR00,
                                   uint32_t *value_out,
                                   uint32_t *bytes_out);
extern _kernel_oserror *jpeg_ctrans_handle(void);
extern _kernel_oserror *vdu5_flush(CoreWS *core_ws);
extern _kernel_oserror *font_absbg(uint32_t bbGGRR00, CoreWS *core_ws);
extern _kernel_oserror *font_absfg(uint32_t bbGGRR00, CoreWS *core_ws);
extern _kernel_oserror *font_coloffset(int32_t offset, CoreWS *core_ws);


extern _kernel_oserror *XColourTrans_GenerateTableGetSize(const _kernel_swi_regs& regs, size_t& size);
extern _kernel_oserror *XColourTrans_GenerateTable(const _kernel_swi_regs& regs);


/* SWI constants supplied by system headers or assembly. */
extern const uint32_t PaletteV;
extern const uint32_t paletteV_Read;
extern const uint32_t paletteV_Complete;
extern const uint32_t SpriteReason_ReadSpriteSize;

#if VectorErrors
extern const _kernel_oserror ErrorBlock_PrintCantUnkColV;
#endif

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

enum {
    ColourTrans_SelectTable = 0,
    ColourTrans_SelectGCOLTable = 1,
    ColourTrans_ReturnGCOL = 2,
    ColourTrans_SetGCOL = 3,
    ColourTrans_ReturnColourNumber = 4,
    ColourTrans_ReturnGCOLForMode = 5,
    ColourTrans_ReturnColourNumberForMode = 6,
    ColourTrans_ReturnOppGCOL = 7,
    ColourTrans_SetOppGCOL = 8,
    ColourTrans_ReturnOppColourNumber = 9,
    ColourTrans_ReturnOppGCOLForMode = 10,
    ColourTrans_ReturnOppColourNumberForMode = 11,
    ColourTrans_GCOLToColourNumber = 12,
    ColourTrans_ColourNumberToGCOL = 13,
    ColourTrans_ReturnFontColours = 14,
    ColourTrans_SetFontColours = 15,
    ColourTrans_InvalidateCache = 16,
    ColourTrans_SetCalibration = 17,
    ColourTrans_ReadCalibration = 18,
    ColourTrans_ConvertDeviceColour = 19,
    ColourTrans_ConvertDevicePalette = 20,
    ColourTrans_ConvertRGBToCIE = 21,
    ColourTrans_ConvertCIEToRGB = 22,
    ColourTrans_WriteCalibrationToFile = 23,
    ColourTrans_ConvertRGBToHSV = 24,
    ColourTrans_ConvertHSVToRGB = 25,
    ColourTrans_ConvertRGBToCMYK = 26,
    ColourTrans_ConvertCMYKToHSV = 27,
    ColourTrans_ReadPalette = 28,
    ColourTrans_SetPalette = 29,
    ColourTrans_SetColour = 30,
    ColourTrans_MiscOp = 31,
    ColourTrans_WriteLoadingsToFile = 32,
    ColourTrans_SetTextColour = 33,
    ColourTrans_SetOppTextColour = 34,
    ColourTrans_GenerateTable = 35
};

typedef struct ColTransContext {
    CoreWS *core_ws;
    CoreJobWS *core_job_ws;
    int32_t handle;
} ColTransContext;


static _kernel_oserror *coltrans_return(ColTransContext *ctx, _kernel_oserror *err) {
    _kernel_oserror *escape_err = disableandcheckescapes(ctx->core_ws);
    if (escape_err) {
        err = escape_err;
    }
    if (err) {
        err = makepersistenterror(ctx->core_ws, err);
    }
    return err;
}

static _kernel_oserror *intcolour_passon(ColTransContext *ctx,
                                        _kernel_swi_regs& regs,
                                        int *pass_on,
                                        int *return_handled) {
    (void)regs;

    if (return_handled) {
        *return_handled = 1;
    }

    _kernel_oserror *err = disableandcheckescapes(ctx->core_ws);
    if (err) {
        err = makepersistenterror(ctx->core_ws, err);
        return err;
    }

    if (pass_on) {
        *pass_on = 1;
    }
    return NULL;
}

#if Medusa
static _kernel_oserror *intcolour_spritemode(Sprite::Area* spriteArea,
                                             uintptr_t nameOrPtr,
                                             uint32_t flags,
                                             OS::Mode& mode)
{
    Sprite::Selector sprite;
    Sprite::Info info;
    
    // flags: Bit 0: nameOrPtr is sprite, else name
    if (!!(flags & 1u))
        sprite = Sprite::Selector(spriteArea, (const char*)nameOrPtr);
    else
        sprite = Sprite::Selector(spriteArea, (Sprite::Header*)nameOrPtr);

    Error* err = info.get(sprite);
    if (err)
        return err;

    mode = info.mode();

    return nullptr;
}

static bool isSpriteAreaPtr(uintptr_t spriteOrMode)
{
    // https://www.riscosopen.org/wiki/documentation/show/ColourTrans%20mode%20identification
    // In:  R0 = mode number, OR
    //      R0 = sprite type, OR
    //      R0 -> mode selector, OR
    //      R0 -> sprite area
    //      R1 -> sprite name, or sprite
    //      R5: Bit 0: R1 -> sprite, else name (only significant when R0 - >sprite area)
    //
    // Out: true if most likey a sprite pointer block. Caller should ensure
    //      any subsequent call to OS_SpriteOp returns any error flag.
        
    // Is this -1 (current mode)?
    if (spriteOrMode == uintptr_t(-1))
        return false;
    
    // Is it an old-fashioned mode number?
    if ((spriteOrMode & ~0xffu) == 0u) 
        return false;

#if Medusa
    // Is it a Sprite::Type? (bit 0 is set for a Type).
    if (!!(spriteOrMode & 1)) 
        return false;

    // Bodge for !Draw, which hopes to fool the system into thinking
    // it has passed a sprite area in by setting R0=256
    if (spriteOrMode == 256) 
        return true;
    
    // Bodge for the Wimp
    if (spriteOrMode == 0x8000) 
        return true;
#endif

    // It's not a mode number, so most likely a pointer. It could be either a
    // mode selector ptr or a sprite area ptr. Determine which:
    //  - Get first word of sprite area/mode selector.
    //  - is bit 0 set?
    //  - if so, it's a mode selector which OS_ReadModeVariable can handle

    uintptr_t firstWord = *(const uintptr_t*)spriteOrMode;
    if ((firstWord & 1u) == 0u)
        return true; // Most likely sprite area pointer.

    // otherwise, mode selector (treat like mode).
    return false;
}

static _kernel_oserror *intcolour_16or32(uintptr_t spriteOrMode,
                                         uintptr_t r1,
                                         uint32_t r5,
                                         bool& is16or32)
{
    _kernel_oserror *err;
    OS::Mode mode(spriteOrMode);

    if (isSpriteAreaPtr(spriteOrMode)) {
        // Get OS::Mode from sprite, returning error if pointing to nonsense.
        if ((err = intcolour_spritemode((Sprite::Area*)spriteOrMode,
                                        r1, r5, mode)) != nullptr)
            return err;

        // mode has been replaced by the sprite's mode.
    }

    int32_t log2bpp;
    uint32_t psr;
    if ((err = OS::xreadModeVariable(mode, OS::ModeVar_Log2BPP, log2bpp, psr)) != nullptr)
        return err;

    is16or32 = (log2bpp == 4 || log2bpp == 5);

    return nullptr;
}
#endif

static _kernel_oserror *intcolour_table_generate(ColTransContext *ctx,
                                                _kernel_swi_regs& regs,
                                                int *pass_on,
                                                int *return_handled);

static _kernel_oserror *intcolour_selecttable(ColTransContext *ctx,
                                             _kernel_swi_regs& regs,
                                             int *pass_on,
                                             int *return_handled)
{
    // Pass through to ColourTrans if destination mode <> -1.
    if (regs.r[2] != -1)
        return intcolour_passon(ctx, regs, pass_on, return_handled);

    // Zero the flags (in r5) unless r0 is a sprite area pointer.
    uint32_t effectiveR5 = isSpriteAreaPtr(regs.r[0]) ? regs.r[5] : 0;

    // store the R5 flags value (zapped to 0 as appropriate)    
    ctx->core_ws->ctrans_selgentab_R5 = effectiveR5;

#if Medusa
    
    bool is_16_or_32 = false;
    _kernel_oserror *err = intcolour_16or32(regs.r[0], regs.r[1], regs.r[5], is_16_or_32);
    if (err)
        return err;

    if (is_16_or_32) {
        if (ctx->core_ws->jpeg_ctransflag == 0u) {
            return intcolour_passon(ctx, regs, pass_on, return_handled);
        }
    }

#endif

    return intcolour_table_generate(ctx, regs, pass_on, return_handled);
}

static _kernel_oserror *intcolour_generatetable(ColTransContext *ctx,
                                               _kernel_swi_regs& regs,
                                               int *pass_on,
                                               int *return_handled) {
    uint32_t top_byte = regs.r[5] >> 24;
    if (top_byte != 0u && (int32_t)regs.r[2] != -1) {
        return intcolour_passon(ctx, regs, pass_on, return_handled);
    }

    ctx->core_ws->ctrans_selgentab_R5 = regs.r[5];

#if Medusa
    // Is source mode 16 or 32bpp?
    bool is16or32 = 0;
    _kernel_oserror *err = intcolour_16or32(regs.r[0], regs.r[1], regs.r[5], is16or32);
    if (err)
        return err;

    if (is16or32) {
        if (ctx->core_ws->jpeg_ctransflag == 0)
            return intcolour_passon(ctx, regs, pass_on, return_handled);
    }
#endif

    return intcolour_table_generate(ctx, regs, pass_on, return_handled);
}

static _kernel_oserror *intcolour_table_generate(ColTransContext *ctx,
                                                _kernel_swi_regs &regs,
                                                int *pass_on,
                                                int *return_handled) {
    (void)pass_on;
    (void)return_handled;

    uint32_t callerR4 = regs.r[4];
    uint32_t callerR5 = regs.r[5]; // can probably bin ctx->core_ws->ctrans_selgentab_R5

    // check for jpeg request
    if (ctx->core_ws->jpeg_ctransflag != 0u) {
        // != 0 if jpeg
        if (regs.r[4] == 0u) { // is it asking for buffer size?
            // size of 32k table descriptor block
            regs.r[4] = 12u;
            return nullptr;
        }

        // should only get here for jpeg request, deep pixels to
        // non-deep strip type
        return jpeg_ctrans_handle();
    }

// intcolour_not_jpeg
    _kernel_oserror *err;

    // Allow ColourTrans calls.. preserving the old state of the flags word
    uint8_t old_passthrough = ctx->core_ws->passthrough;
    ctx->core_ws->passthrough |= passthrough_col;

    uint8_t *out_table = (uint8_t *)(uintptr_t)regs.r[4];   // Return buffer to be filled
    void *temp_table = nullptr;                             // No temporary store allocated yet

    // Return the size of the table of palette entries generated
    regs.r[5] |= 1u << 24;
    size_t temp_table_bytes;
    if ((err = XColourTrans_GenerateTableGetSize(regs, temp_table_bytes)) != nullptr) {
        // Attempt to claim a buffer big enough to put all the physical palette entries into
        err = rma_claim(temp_table_bytes, temp_table);
    }

    if (!err) {
        // Fill the buffer with the physical colours for converting to pixel values
        regs.r[4] = (uint32_t)(uintptr_t)temp_table;
        err = XColourTrans_GenerateTable(regs);
    }

    if (!err) {
        uint32_t effective_r5 = ctx->core_ws->ctrans_selgentab_R5;
        const uint32_t wide_bit = 0x10u;
        uint32_t total_bytes = 0;
        uint32_t entries = temp_table_bytes >> 2;

        for (uint32_t index = 0; index < entries; ++index) {
            uint32_t rgb = ((const uint32_t *)temp_table)[index] & ~0xFFu;

            if (effective_r5 & wide_bit) {
                uint32_t value = 0;
                uint32_t bytes = 0;

                colour_rgbtopixvalwide(ctx->core_ws, rgb,
                                       &value, &bytes);
                if (out_table) {
                    size_t offset = (size_t)index * bytes;
                    if (bytes == 1u) {
                        out_table[offset] = (uint8_t)value;
                    } else if (bytes == 2u) {
                        out_table[offset] = (uint8_t)(value & 0xFFu);
                        out_table[offset + 1] = (uint8_t)((value >> 8) & 0xFFu);
                    } else {
                        ((uint32_t *)(out_table + (index << 2)))[0] = value;
                    }
                }
                total_bytes += bytes;
            } else {
                uint8_t value = colour_rgbtopixval(ctx->core_ws, rgb);
                if (out_table) {
                    out_table[index] = value;
                }
                total_bytes += 1u;
            }
        }

// intcolour_table_return
        // Restore old interception flags
        ctx->core_ws->passthrough = old_passthrough;

        // Release the temporary block of RMA
        err = rma_free(temp_table);

        if (!out_table)              // Were they just reading the size?
            regs.r[4] = total_bytes; //   yes, so modify the return frames entry giving the size
        else
            regs.r[4] = callerR4;
    
        regs.r[5] = callerR5;

        return err;
    }

// intcolour_table_errored
    // Restore the old interception flags
       ctx->core_ws->passthrough = old_passthrough;
    
    // Is there a temporary block to release? (don't overwrite err)
    if (temp_table)
        rma_free(temp_table);

    regs.r[4] = callerR4;
    regs.r[5] = callerR5;

    return err;
}

/* Deal with calling the PaletteV and then read palette. */
uint32_t intcolour_readpalette(uint32_t pixval, uint32_t entries) {
    _kernel_oserror *err;
    uint32_t firstFlash, secondFlash;
    bool complete;

    if ((err = OS_CallPaletteV(pixval, entries, firstFlash, secondFlash, complete)) != nullptr)
        return 0;

    if (complete)
        return firstFlash;

    if ((err = XOS_ReadPalette(pixval, entries,
                               firstFlash, secondFlash)) != nullptr)
    {
        return 0;
    }

    uint32_t mask = 0xF0F0F000u;
    firstFlash &= mask;
    firstFlash |= (firstFlash >> 4);

    return firstFlash;
}

static _kernel_oserror *intcolour_setgcol(ColTransContext *ctx,
                                         _kernel_swi_regs& regs,
                                         int *pass_on,
                                         int *return_handled) {
    _kernel_oserror *err = vdu5_flush(ctx->core_ws);
    if (err) {
        return err;
    }

    uint32_t original_r0 = regs.r[0];
    uint32_t rgb = original_r0 & ~0xFFu;

    if (regs.r[3] & 0x80u) {
        ctx->core_job_ws->screenVars.bgmode = (int32_t)regs.r[4];
        ctx->core_job_ws->screenVars.bgrgb = (int32_t)rgb;
        uint32_t gcol = (uint32_t)ctx->core_job_ws->screenVars.bggcol;
        gcol = (gcol & 0x00FFFFFFu) | 0x80000000u;
        ctx->core_job_ws->screenVars.bggcol = (int32_t)gcol;
    } else {
        ctx->core_job_ws->screenVars.fgmode = (int32_t)regs.r[4];
        ctx->core_job_ws->screenVars.fgrgb = (int32_t)rgb;
        uint32_t gcol = (uint32_t)ctx->core_job_ws->screenVars.fggcol;
        gcol = (gcol & 0x00FFFFFFu) | 0x80000000u;
        ctx->core_job_ws->screenVars.fggcol = (int32_t)gcol;
    }

    regs.r[8] = ColourTrans_ReturnGCOL;
    regs.r[0] = original_r0;
    return intcolour_passon(ctx, regs, pass_on, return_handled);
}

static uint32_t intcolour_opposite(uint32_t bbGGRR00) {
    if ((bbGGRR00 & 0x80000000u) == 0u) {
        bbGGRR00 |= 0xFF000000u;
    } else {
        bbGGRR00 &= ~0xFF000000u;
    }

    if ((bbGGRR00 & 0x00800000u) == 0u) {
        bbGGRR00 |= 0x00FF0000u;
    } else {
        bbGGRR00 &= ~0x00FF0000u;
    }

    if ((bbGGRR00 & 0x00008000u) == 0u) {
        bbGGRR00 |= 0x0000FF00u;
    } else {
        bbGGRR00 &= ~0x0000FF00u;
    }

    return bbGGRR00;
}

static _kernel_oserror *intcolour_retcn(ColTransContext *ctx,
                                       _kernel_swi_regs& regs,
                                       int *pass_on,
                                       int *return_handled) {
    (void)pass_on;
    (void)return_handled;

    regs.r[0] = (uint32_t)colour_rgbtopixval(ctx->core_ws, regs.r[0]);
    return NULL;
}

static _kernel_oserror *intcolour_retmodecn(ColTransContext *ctx,
                                           _kernel_swi_regs& regs,
                                           int *pass_on,
                                           int *return_handled) {
    if ((int32_t)regs.r[1] != -1) {
        return intcolour_passon(ctx, regs, pass_on, return_handled);
    }
    return intcolour_retcn(ctx, regs, pass_on, return_handled);
}

static _kernel_oserror *intcolour_setopgcol(ColTransContext *ctx,
                                           _kernel_swi_regs& regs,
                                           int *pass_on,
                                           int *return_handled) {
    _kernel_oserror *err = vdu5_flush(ctx->core_ws);
    if (err) {
        return err;
    }

    uint32_t original_r0 = regs.r[0];
    uint32_t rgb = original_r0 & ~0xFFu;
    rgb = intcolour_opposite(rgb);

    if (regs.r[3] & 0x80u) {
        ctx->core_job_ws->screenVars.bgmode = (int32_t)regs.r[4];
        ctx->core_job_ws->screenVars.bgrgb = (int32_t)rgb;
        uint32_t gcol = (uint32_t)ctx->core_job_ws->screenVars.bggcol;
        gcol = (gcol & 0x00FFFFFFu) | 0x80000000u;
        ctx->core_job_ws->screenVars.bggcol = (int32_t)gcol;
    } else {
        ctx->core_job_ws->screenVars.fgmode = (int32_t)regs.r[4];
        ctx->core_job_ws->screenVars.fgrgb = (int32_t)rgb;
        uint32_t gcol = (uint32_t)ctx->core_job_ws->screenVars.fggcol;
        gcol = (gcol & 0x00FFFFFFu) | 0x80000000u;
        ctx->core_job_ws->screenVars.fggcol = (int32_t)gcol;
    }

    regs.r[8] = ColourTrans_ReturnOppGCOL;
    regs.r[0] = original_r0;
    return intcolour_passon(ctx, regs, pass_on, return_handled);
}

static _kernel_oserror *intcolour_retoppcn(ColTransContext *ctx,
                                          _kernel_swi_regs& regs,
                                          int *pass_on,
                                          int *return_handled) {
    (void)pass_on;
    (void)return_handled;

    uint32_t rgb = intcolour_opposite(regs.r[0]);
    regs.r[0] = (uint32_t)colour_rgbtopixval(ctx->core_ws, rgb);
    return NULL;
}

static _kernel_oserror *intcolour_retmodeoppcn(ColTransContext *ctx,
                                              _kernel_swi_regs& regs,
                                              int *pass_on,
                                              int *return_handled) {
    if ((int32_t)regs.r[1] != -1) {
        return intcolour_passon(ctx, regs, pass_on, return_handled);
    }
    return intcolour_retoppcn(ctx, regs, pass_on, return_handled);
}

static _kernel_oserror *intcolour_setfontcols(ColTransContext *ctx,
                                             _kernel_swi_regs& regs,
                                             int *pass_on,
                                             int *return_handled) {
    (void)pass_on;
    (void)return_handled;

    /* The original assembly performed a 26-bit mode switch to SVC here.
     * The ColourV handler runs in SVC in 32-bit builds, so we don't mirror
     * that mode-switching trick in C.
     */
    _kernel_oserror *err = vdu5_flush(ctx->core_ws);
    if (err) {
        return err;
    }

    uint32_t bg = regs.r[1];
    uint32_t fg = regs.r[2];
    uint32_t offset = regs.r[3];

#if FontHandleEnsure
    // This now checks for handles <=0 so that the RISCOS_Lib no longer fails,
    // it used to only check for handles of zero - just like the manuals document.
    FontHandle font_handle = (FontHandle)regs.r[0];
    if ((int32_t)font_handle <= 0) {
        if ((err = XFont_CurrentFont(font_handle, bg, fg, offset)) != NULL)
            return err;
    }

    if ((err = XFont_SetFont(font_handle)) != NULL)
        return err;

    regs.r[0] = 0; // Further calls should not change the handle
#endif

    err = font_absbg(bg, ctx->core_ws);
    if (err) {
        return err;
    }

    err = font_absfg(fg, ctx->core_ws);
    if (err) {
        return err;
    }

    ctx->core_job_ws->fontcoloffset = offset;
    err = font_coloffset((int32_t)offset, ctx->core_ws);
    if (err) {
        return err;
    }

#if FontHandleEnsure
    {
        uint32_t font_handle = regs.r[0];
        uint32_t r1 = bg;
        uint32_t r2 = fg;
        uint32_t r3 = offset;
        err = XFont_CurrentFont(font_handle, r1, r2, r3);
        if (err) {
            return err;
        }
        regs.r[0] = font_handle;
    }
#endif

    return NULL;
}

typedef _kernel_oserror *(*ColTransHandler)(ColTransContext *, _kernel_swi_regs&,
                                           int *pass_on, int *return_handled);

static const ColTransHandler intcolour_table[] = {
    intcolour_selecttable,   /* SelectTable */
    intcolour_passon,        /* SelectGCOLTable */
    intcolour_passon,        /* ReturnGCOL */
    intcolour_setgcol,       /* SetGCOL */
    intcolour_retcn,         /* ReturnColourNumber */
    intcolour_passon,        /* ReturnGCOLForMode */
    intcolour_retmodecn,     /* ReturnColourNumberForMode */
    intcolour_passon,        /* ReturnOppGCOL */
    intcolour_setopgcol,     /* SetOppGCOL */
    intcolour_retoppcn,      /* ReturnOppColourNumber */
    intcolour_passon,        /* ReturnOppGCOLForMode */
    intcolour_retmodeoppcn,  /* ReturnOppColourNumberForMode */
    NULL,                    /* GCOLToColourNumber */
    NULL,                    /* ColourNumberToGCOL */
    intcolour_passon,        /* ReturnFontColours */
    intcolour_setfontcols,   /* SetFontColours */
    NULL,                    /* InvalidateCache */
    intcolour_passon,        /* SetCalibration */
    intcolour_passon,        /* ReadCalibration */
    intcolour_passon,        /* ConvertDeviceColour */
    intcolour_passon,        /* ConvertDevicePalette */
    intcolour_passon,        /* ConvertRGBToCIE */
    intcolour_passon,        /* ConvertCIEToRGB */
    intcolour_passon,        /* WriteCalibrationToFile */
    intcolour_passon,        /* ConvertRGBToHSV */
    intcolour_passon,        /* ConvertHSVToRGB */
    intcolour_passon,        /* ConvertRGBToCMYK */
    intcolour_passon,        /* ConvertCMYKToHSV */
    intcolour_passon,        /* ReadPalette */
    intcolour_passon,        /* SetPalette */
    intcolour_passon,        /* SetColour */
    NULL,                    /* MiscOp */
    intcolour_passon,        /* WriteLoadingsToFile */
    NULL,                    /* SetTextColour */
    NULL,                    /* SetOppTextColour */
    intcolour_generatetable  /* GenerateTable */
};

/*
 * The ColourV interception routine.
 */
_kernel_oserror *interceptcolour(CoreWS *core_ws,
                                int* r,
                                int *pass_on) {
    if (pass_on) {
        *pass_on = 0;
    }

    _kernel_swi_regs& regs = (_kernel_swi_regs&)r;

    /* Is this a ColourTrans call we're not interested in? */
    if ((core_ws->passthrough & passthrough_col) != 0u) {
        if (pass_on) {
            *pass_on = 1;
        }
        return NULL;
    }

    /* Pass on if it is a counting pass. */
    if (core_ws->counting_pass != 0u) {
        if (pass_on) {
            *pass_on = 1;
        }
        return NULL;
    }

    if (regs.r[8] < ARRAY_SIZE(intcolour_table)) {
        if (intcolour_table[regs.r[8]] == NULL) {
            if (pass_on) {
                *pass_on = 1;
            }
            return NULL;
        }
    }

    ColTransContext ctx;
    ctx.core_ws = core_ws;
    ctx.handle = (int32_t)core_ws->currenthandle;
    ctx.core_job_ws = core_ws->currentws;

    _kernel_oserror *err = checkpersistenterror(ctx.core_ws);
    if (err) {
        regs.r[0] = (uint32_t)(uintptr_t)err;
        return err;
    }

    err = enableescapes(ctx.core_ws);
    if (err) {
        err = coltrans_return(&ctx, err);
        if (err) {
            regs.r[0] = (uint32_t)(uintptr_t)err;
        }
        return err;
    }

    if (regs.r[8] >= ARRAY_SIZE(intcolour_table)) {
#if VectorErrors
        err = LookupSingle(core_ws, &ErrorBlock_PrintCantUnkColV);
        err = coltrans_return(&ctx, err);
        if (err) {
            regs.r[0] = (uint32_t)(uintptr_t)err;
        }
        return err;
#else
        err = coltrans_return(&ctx, NULL);
        if (err) {
            regs.r[0] = (uint32_t)(uintptr_t)err;
        }
        return err;
#endif
    }

    int return_handled = 0;
    ColTransHandler handler = intcolour_table[regs.r[8]];
    err = handler(&ctx, regs, pass_on, &return_handled);

    if (return_handled) {
        if (err) {
            regs.r[0] = (uint32_t)(uintptr_t)err;
        }
        return err;
    }

    err = coltrans_return(&ctx, err);
    if (err) {
        regs.r[0] = (uint32_t)(uintptr_t)err;
    }
    return err;
}
