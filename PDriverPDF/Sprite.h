#ifndef PDRIVERPDF_SPRITE_H
#define PDRIVERPDF_SPRITE_H

#include "Core/Device.h"

#include "RLib/OS.h"

typedef struct PDriverWS PDriverWS;
typedef struct JobWS JobWS;

struct ColourTransBlock;

/* Sprite handling routines for the PDF printer driver. */
_kernel_oserror *sprite_commonoutput(const Sprite::Selector& spriteIn,
                                     const Sprite::Info& spriteInfo,
                                     const Size& clip,
                                     const ColourTrans::Block* table,
                                     const Sprite::Palette& palette,
                                     bool useMask,
                                     uint32_t log2bpc,
                                     CoreWS& ws);

_kernel_oserror *sprite_mask_commonoutput(const Sprite::Selector& spriteIn,
                                                 const Sprite::Info& spriteInfo,
                                                 const Size& clip,
                                                 CoreWS& ws);


#endif
