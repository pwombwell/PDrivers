#ifndef PDRIVERPDF_SPRITE_H
#define PDRIVERPDF_SPRITE_H

#include "Core/Device.h"

#include "RLib/Geometry/Size.h"
#include "RLib/OS.h"

typedef struct PDriverWS PDriverWS;
typedef struct JobWS JobWS;

struct ColourTransBlock;

/* Sprite handling routines for the PDF printer driver. */
MyError sprite_commonoutput(const Sprite::Selector& spriteIn,
                                     const Sprite::Info& spriteInfo,
                                     const Geometry::Size& clip,
                                     const ColourTrans::Block* table,
                                     const Sprite::Palette& palette,
                                     bool useMask,
                                     uint32_t log2bpc,
                                     CoreWS& ws);

MyError sprite_mask_commonoutput(const Sprite::Selector& spriteIn,
                                                 const Sprite::Info& spriteInfo,
                                                 const Geometry::Size& clip,
                                                 CoreWS& ws);


#endif
