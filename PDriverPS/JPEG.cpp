#include "PDriverPS/JPEG.h"

#include <stddef.h>

#include "Core/Constants.h"
#include "Core/OS.h"
#include "PDriverPS/PDriverPS.h"
#include "PDriverPS/Private.h"

extern const uint32_t ModHandReason_Claim;
extern const uint32_t ModHandReason_Free;

static const uint32_t jpeg_deep_sp32 = 0x301680B5;
static const char jpeg_spname[] = "jp";

static inline uint32_t *jpeg_buffer_sprite_slot(PDriverPSGlobalWorkspace *ps_ws) {
    return (uint32_t *)(ps_ws->globaltempws + jpeg_buffer_sprite);
}

static inline uint32_t *jpeg_buffersp_save_slot(PDriverPSGlobalWorkspace *ps_ws) {
    return (uint32_t *)(ps_ws->globaltempws + jpeg_buffersp_save);
}

static inline uint32_t *jpeg_trans_xdpi_slot(PDriverPSGlobalWorkspace *ps_ws) {
    return (uint32_t *)(ps_ws->globaltempws + jpeg_trans_xdpi);
}

static inline uint32_t *jpeg_trans_ydpi_slot(PDriverPSGlobalWorkspace *ps_ws) {
    return (uint32_t *)(ps_ws->globaltempws + jpeg_trans_ydpi);
}

static _kernel_oserror *jpeg_translate_by(int32_t x,
                                         int32_t y,
                                         PDriverPSGlobalWorkspace *ps_ws) {
    if ((x | y) == 0) {
        return NULL;
    }
    _kernel_oserror *err = output_coordpair(x, y, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("T\n", ps_ws);
}

static _kernel_oserror *jpeg_scaling(const int32_t *scale,
                                    int32_t height,
                                    const CoreJobWorkspace *core_job_ws,
                                    PDriverPSGlobalWorkspace *ps_ws) {
    int32_t scale_x = 1;
    int32_t scale_y = 1;
    int32_t scale_x_den = 1;
    int32_t scale_y_den = 1;

    if (scale) {
        scale_x = scale[0];
        scale_y = scale[1];
        scale_x_den = scale[2];
        scale_y_den = scale[3];
    }

    scale_x <<= core_job_ws->currxeig;
    scale_y <<= core_job_ws->curryeig;

    _kernel_oserror *err = output_coordpair(scale_x, scale_x_den, ps_ws);
    if (err) {
        return err;
    }
    err = output_coordpair(scale_y, scale_y_den, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("SS\n", ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(height, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("JM\n", ps_ws);
}

static _kernel_oserror *jpeg_output_to_buffersprite(uint32_t width,
                                                   uint32_t height,
                                                   uint32_t flags,
                                                    PDriverPSGlobalWorkspace *ps_ws) {
    (void)height;
    (void)flags;

    uint32_t bytes = (width << 3) + 64;
    void *sprite_area = NULL;
    _kernel_oserror *err = XOS_Module(ModHandReason_Claim, NULL, bytes, &sprite_area);
    if (err) {
        return err;
    }

    *jpeg_buffer_sprite_slot(ps_ws) = (uint32_t)(uintptr_t)sprite_area;

    uint32_t *area_words = (uint32_t *)sprite_area;
    area_words[0] = bytes;
    area_words[2] = 16;

    if ((err = XOS_SpriteInitArea(sprite_area)) != nullptr)
        return err;

    uint32_t r[8];
    r[0] = 15 | 256; // Create
    r[1] = (uint32_t)(uintptr_t)sprite_area;
    r[2] = (uint32_t)(uintptr_t)jpeg_spname;
    r[3] = 0;
    r[4] = width;
    r[5] = 2;
    r[6] = jpeg_deep_sp32;
    r[7] = 0;
    if ((err = XOS_SpriteOpB8(r)) != nullptr)
        return err;

    r[0] = 60 | 256; // Switch output to sprite
    r[1] = (uint32_t)(uintptr_t)sprite_area;
    r[2] = (uint32_t)(uintptr_t)jpeg_spname;
    if ((err = XOS_SpriteOpB8(r, r)) != nullptr)
        return err;

    uint32_t *save = jpeg_buffersp_save_slot(ps_ws);
    save[0] = r[0];
    save[1] = r[1];
    save[2] = r[2];
    save[3] = r[3];

    return nullptr;
}

static void jpeg_release_buffersprite(PDriverPSGlobalWorkspace *ps_ws) {
    uint32_t sprite_area = *jpeg_buffer_sprite_slot(ps_ws);
    if (sprite_area == 0) {
        return;
    }

    uint32_t *save = jpeg_buffersp_save_slot(ps_ws);
    uint32_t r[4];
    r[0] = save[0];
    r[1] = save[1];
    r[2] = save[2];
    r[3] = save[3];
    XOS_SpriteOpB4(r);

    (void)XOS_Module(ModHandReason_Free, (void *)(uintptr_t)sprite_area, 0, NULL);
}

static _kernel_oserror *jpeg_psimage_output_from_sprite(const uint8_t *jpeg,
                                                       uint32_t length,
                                                       uint32_t width,
                                                       uint32_t height,
                                                       uint32_t flags,
                                                       PDriverPSGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = XJPEG_PDriverIntercept(0);
    if (err) {
        return err;
    }

    uint32_t sprite_area = *jpeg_buffer_sprite_slot(ps_ws);
    uint8_t *image_base = (uint8_t *)(uintptr_t)sprite_area;
    image_base += sizeof(OS_SpriteOp::Area) + sizeof(OS_SpriteOp::Header);
    image_base += width * 4;
    uint32_t *row = (uint32_t *)image_base;

    int32_t y = 0;
    uint32_t rows_left = height;

    while (rows_left > 0) {
        err = XJPEG_PlotScaled(jpeg, 0, y, NULL, length, 0);
        if (err) {
            return err;
        }

        uint32_t index = 0;
        while (index < (width << 2)) {
            uint32_t pixel = row[index >> 2];

            if (flags == 0) {
                err = output_hexbyte((uint8_t)(pixel & 0xFF), ps_ws);
                if (err) {
                    return err;
                }
                err = output_hexbyte((uint8_t)((pixel >> 8) & 0xFF), ps_ws);
                if (err) {
                    return err;
                }
                err = output_hexbyte((uint8_t)((pixel >> 16) & 0xFF), ps_ws);
                if (err) {
                    return err;
                }
            } else if (flags == 2) {
                uint32_t red = pixel & 0xFF;
                uint32_t green = (pixel >> 8) & 0xFF;
                uint32_t blue = (pixel >> 16) & 0xFF;
                uint32_t grey = red * 5 + green * 9 + blue * 2;
                grey >>= 4;
                err = output_hexbyte((uint8_t)grey, ps_ws);
                if (err) {
                    return err;
                }
            } else {
                err = output_hexbyte((uint8_t)((pixel >> 8) & 0xFF), ps_ws);
                if (err) {
                    return err;
                }
            }

            index += 4;
            if ((index & (31u * 4u)) != 0 && index != (width << 2)) {
                continue;
            }
            err = output_immstring("\n", ps_ws);
            if (err) {
                return err;
            }
            if (index != (width << 2)) {
                continue;
            }
        }

        y -= 2;
        rows_left -= 1;
    }

    return NULL;
}

static _kernel_oserror *jpeg_do_outputL2(const uint8_t *jpeg,
                                        uint32_t length,
                                        uint32_t width,
                                        uint32_t height,
                                        uint32_t flags,
                                        PDriverPSGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_coordpair((int32_t)width, (int32_t)height, ps_ws);
    if (err) {
        return err;
    }

    if ((flags & 1u) != 0) {
        err = output_immstring("J8\n", ps_ws);
        if (err) {
            return err;
        }
        err = ascii85_begin(ps_ws);
        if (err) {
            return err;
        }
        err = ascii85_block(jpeg, length, ps_ws);
        if (err) {
            return err;
        }
        return ascii85_end(ps_ws);
    }

    if (flags == 0) {
        err = output_immstring("J32\n", ps_ws);
        if (err) {
            return err;
        }
        err = ascii85_begin(ps_ws);
        if (err) {
            return err;
        }
        err = ascii85_block(jpeg, length, ps_ws);
        if (err) {
            return err;
        }
        return ascii85_end(ps_ws);
    }

    err = output_immstring("J8G\n", ps_ws);
    if (err) {
        return err;
    }
    err = jpeg_output_to_buffersprite(width, height, flags, ps_ws);
    if (err) {
        return err;
    }
    return jpeg_psimage_output_from_sprite(jpeg, length, width, height, flags, ps_ws);
}

static _kernel_oserror *jpeg_do_output(const uint8_t *jpeg,
                                      uint32_t length,
                                      uint32_t width,
                                      uint32_t height,
                                      uint32_t flags,
                                      PDriverPSJobWorkspace *ps_job_ws,
                                      PDriverPSGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = NULL;

    if (ps_job_ws->joblevel2 != 0) {
        err = jpeg_do_outputL2(jpeg, length, width, height, flags, ps_ws);
        if (err) {
            return err;
        }
    } else {
        err = jpeg_output_to_buffersprite(width, height, flags, ps_ws);
        if (err) {
            return err;
        }
        err = output_coordpair((int32_t)width, (int32_t)height, ps_ws);
        if (err) {
            return err;
        }
        if (flags != 0) {
            err = output_immstring("J8\n", ps_ws);
        } else {
            err = output_immstring("J32\n", ps_ws);
        }
        if (err) {
            return err;
        }
        err = jpeg_psimage_output_from_sprite(jpeg, length, width, height, flags, ps_ws);
        if (err) {
            return err;
        }
    }

    err = output_grestore(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
    return XJPEG_PDriverIntercept(1);
}

static _kernel_oserror *jpeg_trans_matrix_scaling(uint32_t height,
                                                 PDriverPSGlobalWorkspace *ps_ws)
{
    uint32_t xdpi = *jpeg_trans_xdpi_slot(ps_ws);
    uint32_t ydpi = *jpeg_trans_ydpi_slot(ps_ws);

    _kernel_oserror *err = output_coordpair(180, (int32_t)xdpi, ps_ws);
    if (err) {
        return err;
    }
    err = output_coordpair(180, (int32_t)ydpi, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("SS\n", ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace((int32_t)height, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("JM\n", ps_ws);
}

_kernel_oserror *jpeg_ctrans_handle(void) {
    return NULL;
}

_kernel_oserror *jpeg_plotscaled(const uint8_t *jpeg,
                                int32_t x,
                                int32_t y,
                                const int32_t *scale,
                                uint32_t length,
                                uint32_t flags,
                                CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    (void)flags;
    _kernel_oserror *err = NULL;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t info_flags = 0;
    uint32_t xdpi = 0;
    uint32_t ydpi = 0;
    uint32_t type_flags = 0;

    if (core_ws->counting_pass != 0u) {
        return NULL;
    }

    *jpeg_buffer_sprite_slot(ps_ws) = 0;

#if PSCoordSpeedUps
    err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        goto cleanup;
    }
#endif

    err = output_gsave(ps_job_ws, ps_ws);
    if (err) {
        goto cleanup;
    }
    err = jpeg_translate_by(x, y, ps_ws);
    if (err) {
        goto cleanup;
    }

    err = XJPEG_Info(1, jpeg, length, &width, &height, &info_flags, &xdpi, &ydpi);
    if (err) {
        goto cleanup;
    }
    (void)xdpi;
    (void)ydpi;

    err = jpeg_scaling(scale, (int32_t)height, core_job_ws, ps_ws);
    if (err) {
        goto cleanup;
    }

    type_flags = info_flags & 1u;
    if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) != 0) {
        type_flags |= 2u;
    }

    err = jpeg_do_output(jpeg, length, width, height, type_flags, ps_job_ws, ps_ws);

cleanup:
    jpeg_release_buffersprite(ps_ws);
    return err;
}

_kernel_oserror *jpeg_plottransformed(const uint8_t *jpeg,
                                     uint32_t flags,
                                     const int32_t *matrix_or_coords,
                                     uint32_t length,
                                     CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_job_ws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t info_flags = 0;
    uint32_t xdpi = 0;
    uint32_t ydpi = 0;
    uint32_t type_flags = 0;

    if (core_ws->counting_pass != 0u) {
        return NULL;
    }

    *jpeg_buffer_sprite_slot(ps_ws) = 0;

    err = XJPEG_Info(1, jpeg, length, &width, &height, &info_flags, &xdpi, &ydpi);
    if (err) {
        goto cleanup;
    }

    *jpeg_trans_xdpi_slot(ps_ws) = xdpi;
    *jpeg_trans_ydpi_slot(ps_ws) = ydpi;

    type_flags = info_flags & 1u;
    if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) != 0) {
        type_flags |= 2u;
    }

    ps_job_ws->sourceclip_x = 0;
    ps_job_ws->sourceclip_y = 0;

#if PSCoordSpeedUps
    err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        goto cleanup;
    }
#endif

    err = output_gsave(ps_job_ws, ps_ws);
    if (err) {
        goto cleanup;
    }

    if ((flags & 1u) != 0) {
        const int32_t *p = matrix_or_coords;
        for (int i = 0; i < 8; ++i) {
            err = output_numberspace(p[i], ps_ws);
            if (err) {
                goto cleanup;
            }
        }

        int32_t neg_height = -(int32_t)height;
        err = output_coordpair((int32_t)width, neg_height, ps_ws);
        if (err) {
            goto cleanup;
        }
        err = output_immstring("PAR\n", ps_ws);
        if (err) {
            goto cleanup;
        }

        err = output_immstring("1 1 1 1 SS\n", ps_ws);
        if (err) {
            goto cleanup;
        }
        err = output_numberspace((int32_t)height, ps_ws);
        if (err) {
            goto cleanup;
        }
        err = output_immstring("JM\n", ps_ws);
        if (err) {
            goto cleanup;
        }

        err = jpeg_do_output(jpeg, length, width, height, type_flags,
                             ps_job_ws, ps_ws);
        goto cleanup;
    }

    {
        const int32_t *p = matrix_or_coords;
        for (int i = 0; i < 6; ++i) {
            err = output_numberspace(p[i], ps_ws);
            if (err) {
                goto cleanup;
            }
        }
        err = output_immstring("SDM\n", ps_ws);
        if (err) {
            goto cleanup;
        }
        err = jpeg_trans_matrix_scaling(height, ps_ws);
        if (err) {
            goto cleanup;
        }
        err = jpeg_do_output(jpeg, length, width, height, type_flags,
                             ps_job_ws, ps_ws);
    }

cleanup:
    jpeg_release_buffersprite(ps_ws);
    return err;
}
