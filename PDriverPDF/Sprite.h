#ifndef PDRIVERPDF_SPRITE_H
#define PDRIVERPDF_SPRITE_H

#include "Core/Device.h"
#include "PDriverV/Sprite.h"

#include "RLib/OS.h"

typedef struct PDriverPDFGlobalWorkspace PDriverPDFGlobalWorkspace;
typedef struct PDriverPDFJobWorkspace PDriverPDFJobWorkspace;

struct ColourTransBlock;

/* Sprite handling routines for the PDF printer driver. */
_kernel_oserror *sprite_commonoutput(const Sprite::Selector& spriteIn,
                                     const Sprite::Info& spriteInfo,
                                     const Size& clip,
                                     const ColourTransBlock* table,
                                     const Sprite::Palette* palette,
                                     uint32_t mask_flag,
                                     uint32_t log2bpc,
                                     CoreGlobalWorkspace *core_ws);

_kernel_oserror *sprite_mask_commonoutput(const Sprite::Selector& spriteIn,
                                                 const Sprite::Info& spriteInfo,
                                                 const Size& clip,
                                                 CoreGlobalWorkspace *core_ws);


#endif
