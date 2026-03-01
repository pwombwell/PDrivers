#ifndef PDRIVERPDF_SPRITE_H
#define PDRIVERPDF_SPRITE_H

#include "Core/Device.h"

#include "OSLib/OS.h"

typedef struct PDriverPDFGlobalWorkspace PDriverPDFGlobalWorkspace;
typedef struct PDriverPDFJobWorkspace PDriverPDFJobWorkspace;

struct ColourTransBlock;

/* Sprite handling routines for the PDF printer driver. */
_kernel_oserror *sprite_commonoutput(uint32_t reason,
                                    const OS_SpriteOp::Area* area,
                                    OS_SpriteOp::Id id,
                                    int32_t width_pixels,
                                    int32_t height_pixels,
                                    OS::Mode spriteMode,
                                    const ColourTransBlock* table,
                                    const OS::SpritePalette* palette,
                                    uint32_t mask_flag,
                                    uint32_t log2bpc,
                                    CoreGlobalWorkspace *core_ws);
_kernel_oserror *sprite_mask_commonoutput(uint32_t reason,
                                         const OS_SpriteOp::Area* area,
                                         OS_SpriteOp::Id id,
                                         int32_t width_pixels,
                                         int32_t height_pixels,
                                         OS::Mode spriteMode,
                                         uint32_t mask_exists,
                                         uint32_t log2bpc,
                                         CoreGlobalWorkspace *core_ws);

#if Medusa
_kernel_oserror *sprite_make32Ktable(OS::Mode mode,
                                     const ColourTransBlock*& anchorBlock,
                                     PDriverPDFGlobalWorkspace *ps_ws);

extern void sprite_clear32Ktable(PDriverPDFGlobalWorkspace *ps_ws);
extern _kernel_oserror *sprite_free32Ktable(PDriverPDFGlobalWorkspace *ps_ws);
#endif

_kernel_oserror* sprite_checkR5bit4(OS_SpriteOp::Flags areaValue,
                                    const OS_SpriteOp::Area* area,
                                    OS_SpriteOp::Id id,
                                    uint32_t gcol_action,
                                    const OS::SpritePalette*& palettePtr);

#endif
