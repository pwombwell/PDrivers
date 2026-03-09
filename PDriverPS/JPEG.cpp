#include "Core/PDriver.h"
#include "JPEG.h"

#include "GlobalWS.h"
#include "JobWS.h"
#include "PDriverPS.h"
#include "Private.h"

#include "Core/Constants.h"
#include "Core/Job.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include "RLib/OSSpriteOp.h"

#include <stddef.h>

static inline Sprite::Area **jpeg_buffer_sprite_slot(PDriverWS& psWS)
{
    return (Sprite::Area **)&psWS.globaltempws.jpegPlotting.jpeg_buffer_sprite;
}

static inline uint32_t *jpeg_trans_xdpi_slot(PDriverWS& psWS)
{
    return &psWS.globaltempws.jpegPlotting.jpeg_trans_xdpi;
}

static inline uint32_t *jpeg_trans_ydpi_slot(PDriverWS& psWS)
{
    return &psWS.globaltempws.jpegPlotting.jpeg_trans_ydpi;
}

static _kernel_oserror *jpeg_translate_by(int32_t x,
                                         int32_t y,
                                         PDriverWS& psWS)
{
    if ((x | y) == 0) {
        return nullptr;
    }
    _kernel_oserror *err = output_coordpair(x, y, psWS);
    if (err) {
        return err;
    }
    return output_immstring("T\n", psWS);
}

static _kernel_oserror *jpeg_scaling(const int32_t *scale,
                                    int32_t height,
                                    const CoreJobWS *core_job_ws,
                                    PDriverWS& psWS)
{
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

    scale_x <<= core_job_ws->screenVars.currxeig;
    scale_y <<= core_job_ws->screenVars.curryeig;

    _kernel_oserror *err = output_coordpair(scale_x, scale_x_den, psWS);
    if (err) {
        return err;
    }
    err = output_coordpair(scale_y, scale_y_den, psWS);
    if (err) {
        return err;
    }
    err = output_immstring("SS\n", psWS);
    if (err) {
        return err;
    }
    err = output_numberspace(height, psWS);
    if (err) {
        return err;
    }
    return output_immstring("JM\n", psWS);
}

static _kernel_oserror *jpeg_output_to_buffersprite(uint32_t width,
                                                   uint32_t height,
                                                   uint32_t flags,
                                                    PDriverWS& psWS)
{
    (void)height;
    (void)flags;

    uint32_t bytes = (width << 3) + 64;
    void* block;
    _kernel_oserror* err = rma_claim(bytes, block);
    if (err)
        return err;

    Sprite::Area* spriteArea = (Sprite::Area*)block;
    psWS.globaltempws.jpegPlotting.jpeg_buffer_sprite = spriteArea;

    spriteArea->initialiseCheekily(bytes);

    Sprite::Selector selector(spriteArea, "jp");
    static const Sprite::ModeWord jpeg_deep_sp32 = 0x301680B5;

    if ((err = OSSpriteOp::xcreateSprite(selector, false, width, 2,
                                         jpeg_deep_sp32)) != nullptr)
        return err;

    OSSpriteOp::VDUContext& save(psWS.globaltempws.jpegPlotting.jpeg_buffersp_save);
    if ((err = OSSpriteOp::xswitchOutputToSprite(selector, nullptr, save)) != nullptr)
        return err;

    return nullptr;
}

static void jpeg_release_buffersprite(PDriverWS& psWS)
{
    Sprite::Area* sprite_area = *jpeg_buffer_sprite_slot(psWS);
    if (sprite_area == nullptr)
        return;

    const OSSpriteOp::VDUContext& save(psWS.globaltempws.jpegPlotting.jpeg_buffersp_save);
    (void)save.restore();

    (void)rma_free(sprite_area);
}

static _kernel_oserror *jpeg_psimage_output_from_sprite(const uint8_t *jpeg,
                                                       uint32_t length,
                                                       uint32_t width,
                                                       uint32_t height,
                                                       uint32_t flags,
                                                       PDriverWS& psWS)
{
    _kernel_oserror *err = XJPEG_PDriverIntercept(0);
    if (err) {
        return err;
    }

    Sprite::Area* spriteArea = psWS.globaltempws.jpegPlotting.jpeg_buffer_sprite;
    Sprite::Header* firstSprite = spriteArea->firstSprite();

    uint8_t* image_base = firstSprite->imagePtr();
    image_base += width * 4; // -> 2nd row (ie bottom row) of sprite image
    uint32_t *row = (uint32_t *)image_base;

    int32_t y = 0; // JPEG y plot coord starts at 0
    uint32_t rows_left = height;

    while (rows_left > 0) {
        err = XJPEG_PlotScaled(jpeg, 0, y, nullptr, length, 0);
        if (err) {
            return err;
        }

        uint32_t index = 0;
        while (index < (width << 2)) {
            uint32_t pixel = row[index >> 2];

            if (flags == 0) {
                err = output_hexbyte((uint8_t)(pixel & 0xFF), psWS);
                if (err) {
                    return err;
                }
                err = output_hexbyte((uint8_t)((pixel >> 8) & 0xFF), psWS);
                if (err) {
                    return err;
                }
                err = output_hexbyte((uint8_t)((pixel >> 16) & 0xFF), psWS);
                if (err) {
                    return err;
                }
            } else if (flags == 2) {
                uint32_t red = pixel & 0xFF;
                uint32_t green = (pixel >> 8) & 0xFF;
                uint32_t blue = (pixel >> 16) & 0xFF;
                uint32_t grey = red * 5 + green * 9 + blue * 2;
                grey >>= 4;
                err = output_hexbyte((uint8_t)grey, psWS);
                if (err) {
                    return err;
                }
            } else {
                err = output_hexbyte((uint8_t)((pixel >> 8) & 0xFF), psWS);
                if (err) {
                    return err;
                }
            }

            index += 4;
            if ((index & (31u * 4u)) != 0 && index != (width << 2)) {
                continue;
            }
            err = output_immstring("\n", psWS);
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

    return nullptr;
}

static _kernel_oserror *jpeg_do_outputL2(const uint8_t *jpeg,
                                        uint32_t length,
                                        uint32_t width,
                                        uint32_t height,
                                        uint32_t flags,
                                        PDriverWS& psWS)
{
    JobWS& jobWS(toJobWS(*psWS.currentws));
    _kernel_oserror *err = output_coordpair((int32_t)width, (int32_t)height, psWS);
    if (err)
        return err;

    if ((flags & 1u) != 0) {
        if ((err = output_immstring("J8\n", psWS)) != nullptr)
            return err;

        Ascii85 ascii85(jobWS.sharedOutput().ascii85LineBuffer(), jobWS.jobhandle);

        // Somehow, force a bput_flush() - it's easily done, but can I
        // ensure it's done without forgetting?  There're no asserts
        // and no exceptions. c++98, but bput_flush() could error.
        if ((err = bput_flush(jobWS)) != nullptr)
            return err;

        if ((err = ascii85.output(jpeg, length)) != nullptr)
            return err;

        return ascii85.end();
    }

    if (flags == 0) {
        if ((err = output_immstring("J32\n", psWS)) != nullptr)
            return err;

        Ascii85 ascii85(jobWS.sharedOutput().ascii85LineBuffer(), jobWS.jobhandle);

        if ((err = bput_flush(jobWS)) != nullptr)
            return err;
        if ((err = ascii85.output(jpeg, length)) != nullptr)
            return err;

        return ascii85.end();
    }

    err = output_immstring("J8G\n", psWS);
    if (err) {
        return err;
    }
    err = jpeg_output_to_buffersprite(width, height, flags, psWS);
    if (err) {
        return err;
    }
    return jpeg_psimage_output_from_sprite(jpeg, length, width, height, flags, psWS);
}

static _kernel_oserror *jpeg_do_output(const uint8_t *jpeg,
                                      uint32_t length,
                                      uint32_t width,
                                      uint32_t height,
                                      uint32_t flags,
                                      JobWS& jobWS,
                                      PDriverWS& psWS)
{
    _kernel_oserror *err = nullptr;

    if (jobWS.joblevel2 != 0) {
        err = jpeg_do_outputL2(jpeg, length, width, height, flags, psWS);
        if (err) {
            return err;
        }
    } else {
        err = jpeg_output_to_buffersprite(width, height, flags, psWS);
        if (err) {
            return err;
        }
        err = output_coordpair((int32_t)width, (int32_t)height, psWS);
        if (err) {
            return err;
        }
        if (flags != 0) {
            err = output_immstring("J8\n", psWS);
        } else {
            err = output_immstring("J32\n", psWS);
        }
        if (err) {
            return err;
        }
        err = jpeg_psimage_output_from_sprite(jpeg, length, width, height, flags, psWS);
        if (err) {
            return err;
        }
    }

    err = output_grestore(jobWS, psWS);
    if (err) {
        return err;
    }
    return XJPEG_PDriverIntercept(1);
}

static _kernel_oserror *jpeg_trans_matrix_scaling(uint32_t height,
                                                 PDriverWS& psWS)
{
    uint32_t xdpi = *jpeg_trans_xdpi_slot(psWS);
    uint32_t ydpi = *jpeg_trans_ydpi_slot(psWS);

    _kernel_oserror *err = output_coordpair(180, (int32_t)xdpi, psWS);
    if (err) {
        return err;
    }
    err = output_coordpair(180, (int32_t)ydpi, psWS);
    if (err) {
        return err;
    }
    err = output_immstring("SS\n", psWS);
    if (err) {
        return err;
    }
    err = output_numberspace((int32_t)height, psWS);
    if (err) {
        return err;
    }
    return output_immstring("JM\n", psWS);
}

_kernel_oserror *jpeg_ctrans_handle(void) {
    return nullptr;
}

_kernel_oserror *jpeg_plotscaled(const uint8_t *jpeg,
                                int32_t x,
                                int32_t y,
                                const int32_t *scale,
                                uint32_t length,
                                uint32_t flags,
                                CoreWS& ws)
{
        CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    (void)flags;
    _kernel_oserror *err = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t info_flags = 0;
    uint32_t xdpi = 0;
    uint32_t ydpi = 0;
    uint32_t type_flags = 0;

    if (ws.counting_pass != 0u) {
        return nullptr;
    }

    *jpeg_buffer_sprite_slot(psWS) = 0;

#if PSCoordSpeedUps
    err = ensure_OScoords(*ps_job_ws, psWS);
    if (err) {
        goto cleanup;
    }
#endif

    err = output_gsave(*ps_job_ws, psWS);
    if (err) {
        goto cleanup;
    }
    err = jpeg_translate_by(x, y, psWS);
    if (err) {
        goto cleanup;
    }

    err = XJPEG_Info(1, jpeg, length, &width, &height, &info_flags, &xdpi, &ydpi);
    if (err) {
        goto cleanup;
    }
    (void)xdpi;
    (void)ydpi;

    err = jpeg_scaling(scale, (int32_t)height, core_job_ws, psWS);
    if (err) {
        goto cleanup;
    }

    type_flags = info_flags & 1u;
    if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) != 0) {
        type_flags |= 2u;
    }

    err = jpeg_do_output(jpeg, length, width, height, type_flags, *ps_job_ws, psWS);

cleanup:
    jpeg_release_buffersprite(psWS);
    return err;
}

_kernel_oserror *jpeg_plottransformed(const uint8_t *jpeg,
                                     uint32_t flags,
                                     const int32_t *matrix_or_coords,
                                     uint32_t length,
                                     CoreWS& ws)
{
        CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t info_flags = 0;
    uint32_t xdpi = 0;
    uint32_t ydpi = 0;
    uint32_t type_flags = 0;

    if (ws.counting_pass != 0u) {
        return nullptr;
    }

    *jpeg_buffer_sprite_slot(psWS) = 0;

    err = XJPEG_Info(1, jpeg, length, &width, &height, &info_flags, &xdpi, &ydpi);
    if (err) {
        goto cleanup;
    }

    *jpeg_trans_xdpi_slot(psWS) = xdpi;
    *jpeg_trans_ydpi_slot(psWS) = ydpi;

    type_flags = info_flags & 1u;
    if ((core_job_ws->info.features & PDriverInfo::Colour_Colour) != 0) {
        type_flags |= 2u;
    }

    ps_job_ws->sourceclip_x = 0;
    ps_job_ws->sourceclip_y = 0;

#if PSCoordSpeedUps
    err = ensure_OScoords(*ps_job_ws, psWS);
    if (err) {
        goto cleanup;
    }
#endif

    err = output_gsave(*ps_job_ws, psWS);
    if (err) {
        goto cleanup;
    }

    if ((flags & 1u) != 0) {
        const int32_t *p = matrix_or_coords;
        for (int i = 0; i < 8; ++i) {
            err = output_numberspace(p[i], psWS);
            if (err) {
                goto cleanup;
            }
        }

        int32_t neg_height = -(int32_t)height;
        err = output_coordpair((int32_t)width, neg_height, psWS);
        if (err) {
            goto cleanup;
        }
        err = output_immstring("PAR\n", psWS);
        if (err) {
            goto cleanup;
        }

        err = output_immstring("1 1 1 1 SS\n", psWS);
        if (err) {
            goto cleanup;
        }
        err = output_numberspace((int32_t)height, psWS);
        if (err) {
            goto cleanup;
        }
        err = output_immstring("JM\n", psWS);
        if (err) {
            goto cleanup;
        }

        err = jpeg_do_output(jpeg, length, width, height, type_flags,
                             *ps_job_ws, psWS);
        goto cleanup;
    }

    {
        const int32_t *p = matrix_or_coords;
        for (int i = 0; i < 6; ++i) {
            err = output_numberspace(p[i], psWS);
            if (err) {
                goto cleanup;
            }
        }
        err = output_immstring("SDM\n", psWS);
        if (err) {
            goto cleanup;
        }
        err = jpeg_trans_matrix_scaling(height, psWS);
        if (err) {
            goto cleanup;
        }
        err = jpeg_do_output(jpeg, length, width, height, type_flags,
                             *ps_job_ws, psWS);
    }

cleanup:
    jpeg_release_buffersprite(psWS);
    return err;
}
