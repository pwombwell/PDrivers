#ifndef PDRIVERPDF_SPRITE_H
#define PDRIVERPDF_SPRITE_H

#include "Core/Device.h"

typedef struct PDriverPDFGlobalWorkspace PDriverPDFGlobalWorkspace;
typedef struct PDriverPDFJobWorkspace PDriverPDFJobWorkspace;

/* Sprite handling routines for the PDF printer driver. */
_kernel_oserror *sprite_commonoutput(uint32_t reason,
                                    const void *sprite_area,
                                    const void *sprite_name_or_ptr,
                                    int32_t width_pixels,
                                    int32_t height_pixels,
                                    uint32_t sprite_mode,
                                    const void *trans_table,
                                    uint32_t mask_flag,
                                    uint32_t log2bpc,
                                    CoreGlobalWorkspace *core_ws);
_kernel_oserror *sprite_mask_commonoutput(uint32_t reason,
                                         const void *sprite_area,
                                         const void *sprite_name_or_ptr,
                                         int32_t width_pixels,
                                         int32_t height_pixels,
                                         uint32_t sprite_mode,
                                         uint32_t mask_exists,
                                         uint32_t log2bpc,
                                         CoreGlobalWorkspace *core_ws);

#if Medusa
_kernel_oserror *sprite_make32Ktable(uint32_t sprite_mode,
                                    PDriverPDFGlobalWorkspace *ps_ws,
                                    const void **table_out);

void sprite_clear32Ktable(PDriverPDFGlobalWorkspace *ps_ws);
_kernel_oserror *sprite_free32Ktable(PDriverPDFGlobalWorkspace *ps_ws);
#endif

#endif
