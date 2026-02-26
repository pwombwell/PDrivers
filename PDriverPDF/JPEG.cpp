#include "PDriverPDF/JPEG.h"

#include <stddef.h>

#include "Core/Constants.h"
#include "Core/OS.h"
#include "PDriverPDF/PDriverPDF.h"
#define PDRIVERPDF_PRIVATE_NO_COMPAT_MACROS
#include "PDriverPDF/Private.h"

extern const uint32_t ModHandReason_Claim;
extern const uint32_t ModHandReason_Free;

static const uint32_t jpeg_deep_sp32 = 0x301680B5;
static const char jpeg_spname[] = "jp";

static _kernel_oserror *jpeg_output_realspace(int32_t handle,
                                             PDriverPDFGlobalWorkspace *ps_ws,
                                             int32_t numerator,
                                             int32_t denominator) {
    _kernel_oserror *err = output_real(numerator, denominator, ps_ws);
    if (err) {
        return err;
    }
    return output_character(' ', ps_ws);
}

static _kernel_oserror *jpeg_output_fixed16_16_space(int32_t handle,
                                                    PDriverPDFGlobalWorkspace *ps_ws,
                                                    int32_t value) {
    return jpeg_output_realspace(handle, ps_ws, value, 65536);
}

static _kernel_oserror *jpeg_output_fixed24_8_space(int32_t handle,
                                                   PDriverPDFGlobalWorkspace *ps_ws,
                                                   int32_t value) {
    return jpeg_output_realspace(handle, ps_ws, value, 256);
}

_kernel_oserror *jpeg_ctrans_handle(void) {
    return NULL;
}

_kernel_oserror *jpeg_plotscaled(int32_t handle,
                                const uint8_t *jpeg,
                                int32_t x,
                                int32_t y,
                                const int32_t *scale,
                                uint32_t length,
                                uint32_t flags,
                                CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    (void)flags;
    _kernel_oserror *err = NULL;

    if (core_ws->counting_pass != 0u) {
        return NULL;
    }

    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t info_flags = 0;
    uint32_t xdpi = 0;
    uint32_t ydpi = 0;
    err = XJPEG_Info(1, jpeg, length, &width, &height, &info_flags, &xdpi, &ydpi);
    if (err) {
        return err;
    }
    (void)xdpi;
    (void)ydpi;

    uint32_t xobj_id = 0;
    err = pdf_register_image(jpeg, length, width, height,
                             info_flags & 1u, &xobj_id,
                             ps_job_ws, ps_ws);
    if (err) {
        return err;
    }

    int32_t xmag = 1;
    int32_t ymag = 1;
    int32_t xdiv = 1;
    int32_t ydiv = 1;
    if (scale) {
        xmag = scale[0];
        ymag = scale[1];
        xdiv = scale[2];
        ydiv = scale[3];
    }

    int64_t scale_x = (int64_t)width * xmag * (1 << core_job_ws->currxeig);
    int64_t scale_y = (int64_t)height * ymag * (1 << core_job_ws->curryeig);
    scale_x = xdiv ? (scale_x / xdiv) : scale_x;
    scale_y = ydiv ? (scale_y / ydiv) : scale_y;

    int32_t draw_w = (int32_t)scale_x;
    int32_t draw_h = (int32_t)scale_y;
    int32_t draw_x = x;
    int32_t draw_y = y;

    err = output_immstring("q\n", ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(draw_w, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(0, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(0, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(draw_h, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(draw_x, ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(draw_y, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("cm\n", ps_ws);
    if (err) {
        return err;
    }

    err = output_immstring("/Im", ps_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)xobj_id, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring(" Do\nQ\n", ps_ws);
    if (err) {
        return err;
    }

    return NULL;
}

_kernel_oserror *jpeg_plottransformed(int32_t handle,
                                     const uint8_t *jpeg,
                                     uint32_t flags,
                                     const int32_t *matrix_or_coords,
                                     uint32_t length,
                                     CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;

    if (core_ws->counting_pass != 0u) {
        return NULL;
    }

    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t info_flags = 0;
    uint32_t xdpi = 0;
    uint32_t ydpi = 0;
    err = XJPEG_Info(1, jpeg, length, &width, &height, &info_flags, &xdpi, &ydpi);
    if (err) {
        return err;
    }

    uint32_t xobj_id = 0;
    err = pdf_register_image(jpeg, length, width, height,
                             info_flags & 1u, &xobj_id,
                             ps_job_ws, ps_ws);
    if (err) {
        return err;
    }

    err = output_immstring("q\n", ps_ws);
    if (err) {
        return err;
    }

    if ((flags & 1u) != 0u) {
        const int32_t *p = matrix_or_coords;
        int32_t x0 = p[0];
        int32_t y0 = p[1];
        int32_t x1 = p[2];
        int32_t y1 = p[3];
        int32_t x3 = p[6];
        int32_t y3 = p[7];

        int32_t a = x1 - x0;
        int32_t b = y1 - y0;
        int32_t c = x3 - x0;
        int32_t d = y3 - y0;
        int32_t e = x0;
        int32_t f = y0;

        err = jpeg_output_fixed24_8_space(handle, ps_ws, a);
        if (err) {
            return err;
        }
        err = jpeg_output_fixed24_8_space(handle, ps_ws, b);
        if (err) {
            return err;
        }
        err = jpeg_output_fixed24_8_space(handle, ps_ws, c);
        if (err) {
            return err;
        }
        err = jpeg_output_fixed24_8_space(handle, ps_ws, d);
        if (err) {
            return err;
        }
        err = jpeg_output_fixed24_8_space(handle, ps_ws, e);
        if (err) {
            return err;
        }
        err = jpeg_output_fixed24_8_space(handle, ps_ws, f);
        if (err) {
            return err;
        }
    } else {
        const int32_t *p = matrix_or_coords;
        err = jpeg_output_fixed16_16_space(handle, ps_ws, p[0]);
        if (err) {
            return err;
        }
        err = jpeg_output_fixed16_16_space(handle, ps_ws, p[1]);
        if (err) {
            return err;
        }
        err = jpeg_output_fixed16_16_space(handle, ps_ws, p[2]);
        if (err) {
            return err;
        }
        err = jpeg_output_fixed16_16_space(handle, ps_ws, p[3]);
        if (err) {
            return err;
        }
        err = jpeg_output_fixed24_8_space(handle, ps_ws, p[4]);
        if (err) {
            return err;
        }
        err = jpeg_output_fixed24_8_space(handle, ps_ws, p[5]);
        if (err) {
            return err;
        }
        err = output_immstring("cm\n", ps_ws);
        if (err) {
            return err;
        }

        uint32_t xdpi_scale = xdpi;
        uint32_t ydpi_scale = ydpi;
        if (xdpi_scale == 0u) {
            xdpi_scale = 180u;
        }
        if (ydpi_scale == 0u) {
            ydpi_scale = 180u;
        }

        err = jpeg_output_realspace(handle, ps_ws, 180, (int32_t)xdpi_scale);
        if (err) {
            return err;
        }
        err = output_numberspace(0, ps_ws);
        if (err) {
            return err;
        }
        err = output_numberspace(0, ps_ws);
        if (err) {
            return err;
        }
        err = jpeg_output_realspace(handle, ps_ws, 180, (int32_t)ydpi_scale);
        if (err) {
            return err;
        }
        err = output_numberspace(0, ps_ws);
        if (err) {
            return err;
        }
        err = output_numberspace(0, ps_ws);
        if (err) {
            return err;
        }
        err = output_immstring("cm\n", ps_ws);
        if (err) {
            return err;
        }

        err = output_numberspace((int32_t)width, ps_ws);
        if (err) {
            return err;
        }
        err = output_numberspace(0, ps_ws);
        if (err) {
            return err;
        }
        err = output_numberspace(0, ps_ws);
        if (err) {
            return err;
        }
        err = output_numberspace((int32_t)height, ps_ws);
        if (err) {
            return err;
        }
        err = output_numberspace(0, ps_ws);
        if (err) {
            return err;
        }
        err = output_numberspace(0, ps_ws);
        if (err) {
            return err;
        }
    }

    err = output_immstring("cm\n", ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("/Im", ps_ws);
    if (err) {
        return err;
    }
    err = output_number((int32_t)xobj_id, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring(" Do\nQ\n", ps_ws);
    if (err) {
        return err;
    }

    return NULL;
}
