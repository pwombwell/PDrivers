#ifndef PDRIVERPS_SPRITE_H
#define PDRIVERPS_SPRITE_H

#include "Core/Device.h"

typedef struct PDriverPSGlobalWorkspace PDriverPSGlobalWorkspace;
typedef struct PDriverPSJobWorkspace PDriverPSJobWorkspace;

/* Sprite handling routines for the PostScript printer driver. */
_kernel_oserror *sprite_commonoutput(const Sprite::Selector& sprite,
                                     const Sprite::Info& spriteInfo,
                                    int32_t width_pixels, // width of clipped region
                                    int32_t height_pixels,
                                     const ColourTransBlock *table,
                                     const Sprite::Palette* palette,
                                    uint32_t mask_flag,
                                    uint32_t log2bpc,
                                    CoreGlobalWorkspace *core_ws);
_kernel_oserror *sprite_mask_commonoutput(const Sprite::Selector& sprite,
                                     const Sprite::Info& spriteInfo,
                                         int32_t width_pixels,
                                         int32_t height_pixels,
                                         uint32_t sprite_mode,
                                         uint32_t mask_exists,
                                         uint32_t log2bpc,
                                         CoreGlobalWorkspace *core_ws);

#if Medusa
_kernel_oserror *sprite_output32bpp(const Sprite::Selector& sprite,
                                     const Sprite::Info& spriteInfo,
                                   uint32_t width_pixels,
                                   uint32_t height_pixels,
                                   uint32_t mask_flag,
                                   PDriverPSJobWorkspace *ps_job_ws,
                                   PDriverPSGlobalWorkspace *ps_ws);
_kernel_oserror *sprite_output16bpp(const Sprite::Selector& sprite,
                                     const Sprite::Info& spriteInfo,
                                   uint32_t width_pixels,
                                   uint32_t height_pixels,
                                   uint32_t mask_flag,
                                   PDriverPSJobWorkspace *ps_job_ws,
                                   PDriverPSGlobalWorkspace *ps_ws);
#endif

#endif
