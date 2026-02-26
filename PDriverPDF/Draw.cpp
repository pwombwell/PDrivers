#include "Core/Draw.h"

#include <stddef.h>
#include <stdint.h>

#include "Core/MsgCode.h"
#include "Core/OS.h"
#include "PDriverPDF/Colour.h"
#include "PDriverPDF/PDriverPDF.h"
#define PDRIVERPDF_PRIVATE_NO_COMPAT_MACROS
#include "PDriverPDF/Private.h"

extern const uint32_t ModHandReason_Claim;
extern const uint32_t ModHandReason_Free;

/* Error blocks from assembler. */
extern const _kernel_oserror ErrorBlock_BadPathElement;
extern const _kernel_oserror ErrorBlock_BadPathSequence;

_kernel_oserror *pdriver_escape_error(void);

/* Draw call handling routines for the PDF printer driver. */

static const int32_t *draw_matrix_ptr = NULL;
static int32_t draw_offset_x = 0;
static int32_t draw_offset_y = 0;

static _kernel_oserror *draw_output_fixed24_8_space(int64_t value_24_8,
                                                    int32_t offset_os,
                                                    PDriverPDFGlobalWorkspace *ps_ws)
{
    /* Draw internal units are 24.8 fixed in OS units (1/256th OS unit). */
    const int64_t denom = 256;
    int64_t total = value_24_8 + ((int64_t)offset_os * denom);

    int sign = 0;
    if (total < 0) {
        sign = 1;
        total = -total;
    }

    int64_t integer = total / denom;
    int64_t rem = total % denom;

    int64_t frac = 0;
    if (rem != 0) {
        frac = (rem * 10000 + (denom / 2)) / denom;
        if (frac == 10000) {
            frac = 0;
            integer += 1;
        }
    }

    _kernel_oserror *err = NULL;
    if (sign) {
        err = output_character('-', ps_ws);
        if (err) {
            return err;
        }
    }

    err = output_number((int32_t)integer, ps_ws);
    if (err) {
        return err;
    }

    if (frac != 0) {
        char buf[6];
        buf[0] = '.';
        buf[1] = (char)('0' + (frac / 1000) % 10);
        buf[2] = (char)('0' + (frac / 100) % 10);
        buf[3] = (char)('0' + (frac / 10) % 10);
        buf[4] = (char)('0' + (frac % 10));
        buf[5] = '\0';

        int end = 4;
        while (end > 1 && buf[end] == '0') {
            buf[end] = '\0';
            --end;
        }

        err = output_immstring(buf, ps_ws);
        if (err) {
            return err;
        }
    }

    return output_character(' ', ps_ws);
}

static _kernel_oserror *draw_output_fixed24_8_space_no_offset(int64_t value_24_8,
                                                             PDriverPDFGlobalWorkspace *ps_ws)
{
    return draw_output_fixed24_8_space(value_24_8, 0, ps_ws);
}

static _kernel_oserror *pdf_setlinewidth(int32_t width,
                                         PDriverPDFGlobalWorkspace *ps_ws)
{
    _kernel_oserror *err = draw_output_fixed24_8_space_no_offset(width, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("w\n", ps_ws);
}

static _kernel_oserror *pdf_stroke(PDriverPDFGlobalWorkspace *ps_ws) {
    return output_immstring("S\n", ps_ws);
}

static _kernel_oserror *pdf_fill(PDriverPDFGlobalWorkspace *ps_ws) {
    return output_immstring("f\n", ps_ws);
}

static _kernel_oserror *pdf_fill_eo(PDriverPDFGlobalWorkspace *ps_ws) {
    return output_immstring("f*\n", ps_ws);
}

static inline CoreGlobalWorkspace *core_ws_from_ps(PDriverPDFGlobalWorkspace *ps_ws) {
    return (CoreGlobalWorkspace *)ps_ws;
}

enum {
    DrawPath_End = 0,
    DrawPath_Continue = 1,
    DrawPath_Move = 2,
    DrawPath_SpecialMove = 3,
    DrawPath_CloseWithGap = 4,
    DrawPath_CloseWithLine = 5,
    DrawPath_Bezier = 6,
    DrawPath_Gap = 7,
    DrawPath_Line = 8
};

#if PSDebugEscapes
static _kernel_oserror *readescapestate(int *escaped) {
    _kernel_oserror *err = XOS_ReadEscapeState(escaped);
    if (!err) {
        volatile uint32_t *debug_ptr = (volatile uint32_t *)(uintptr_t)0x100000;
        *debug_ptr = (*escaped) ? 1u : 0u;
    }
    return err;
}
#endif

static _kernel_oserror *draw_check_escape(void) {
    int escaped = 0;
#if PSDebugEscapes
    _kernel_oserror *err = readescapestate(&escaped);
#else
    _kernel_oserror *err = XOS_ReadEscapeState(&escaped);
#endif
    if (err) {
        return err;
    }
    if (escaped) {
        return pdriver_escape_error();
    }
    return NULL;
}

static _kernel_oserror *draw_outputcoords(int32_t x, int32_t y,
                                          PDriverPDFGlobalWorkspace *ps_ws)
{
    int64_t x_out = x;
    int64_t y_out = y;

    if (draw_matrix_ptr) {
        int64_t a = draw_matrix_ptr[0];
        int64_t b = draw_matrix_ptr[1];
        int64_t c = draw_matrix_ptr[2];
        int64_t d = draw_matrix_ptr[3];
        int64_t e = draw_matrix_ptr[4];
        int64_t f = draw_matrix_ptr[5];

        x_out = ((a * x) + (c * y)) >> 16;
        x_out += e;
        y_out = ((b * x) + (d * y)) >> 16;
        y_out += f;
    }

    _kernel_oserror *err = draw_output_fixed24_8_space(x_out, draw_offset_x, ps_ws);
    if (err) {
        return err;
    }
    return draw_output_fixed24_8_space(y_out, draw_offset_y, ps_ws);
}

static _kernel_oserror *draw_moveto(int32_t x,
                                    int32_t y,
                                    PDriverPDFGlobalWorkspace *ps_ws)
{
    _kernel_oserror *err = draw_outputcoords(x, y, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("m\n", ps_ws);
    if (err) {
        return err;
    }
    return draw_check_escape();
}

static _kernel_oserror *draw_lineto(int32_t x,
                                    int32_t y,
                                    PDriverPDFGlobalWorkspace *ps_ws)
{
    _kernel_oserror *err = draw_outputcoords(x, y, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("l\n", ps_ws);
    if (err) {
        return err;
    }
    return draw_check_escape();
}

static _kernel_oserror *draw_curveto(int32_t x, int32_t y,
                                     PDriverPDFGlobalWorkspace *ps_ws)
{
    _kernel_oserror *err = draw_outputcoords(x, y, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("c\n", ps_ws);
    if (err) {
        return err;
    }
    return draw_check_escape();
}

static _kernel_oserror *draw_closepath(PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_immstring("h\n", ps_ws);
    if (err) {
        return err;
    }
    return draw_check_escape();
}

static _kernel_oserror *draw_closeandfillpath(PDriverPDFGlobalWorkspace *ps_ws) {
    _kernel_oserror *err = output_immstring("h\nf\n", ps_ws);
    if (err) {
        return err;
    }
    return draw_check_escape();
}

/* Output the dash pattern pointed to by dash. */
static _kernel_oserror *draw_outputdashpattern(const uint32_t *dash,
                                               PDriverPDFGlobalWorkspace *ps_ws) 
{
    if (dash == NULL) {
        return NULL;
    }

    _kernel_oserror *err = output_immstring("[ ", ps_ws);
    if (err) {
        return err;
    }

    uint32_t count = dash[1];
    const uint32_t *p = dash + 2;
    for (uint32_t i = 0; i < count; ++i) {
        err = draw_output_fixed24_8_space_no_offset((int64_t)p[i], ps_ws);
        if (err) {
            return err;
        }
    }

    err = output_immstring("] ", ps_ws);
    if (err) {
        return err;
    }

    err = draw_output_fixed24_8_space_no_offset((int64_t)dash[0], ps_ws);
    if (err) {
        return err;
    }

    return output_immstring("d\n", ps_ws);
}

/* Output the cap and join specification. */
static _kernel_oserror *draw_outputcapandjoin(const uint32_t *cap_join,
                                              PDriverPDFGlobalWorkspace *ps_ws)
{
    uint32_t cap_join_word = cap_join[0];
    uint32_t miter = cap_join[1];
    int32_t cap = (int32_t)(cap_join_word & 0xFF);
    int32_t join = (int32_t)((cap_join_word >> 8) & 0xFF);

    _kernel_oserror *err = output_numberspace(cap, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("J\n", ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace(join, ps_ws);
    if (err) {
        return err;
    }
    err = output_immstring("j\n", ps_ws);
    if (err) {
        return err;
    }
    err = output_numberspace((int32_t)miter, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("M\n", ps_ws);
}

/* Output the Draw transformation (matrix then origin-usersoffset) and flatness.
 * A "gsave" is emitted first.
 */
static _kernel_oserror *draw_outputtransformandflatness(const int32_t *matrix,
                                                       int32_t flatness,
                                                       CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    static const int32_t default_matrix[6] = {
        0x10000, 0, 0, 0x10000, 0, 0
    };

#if PSCoordSpeedUps
    _kernel_oserror *err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
    err = colour_ensure(core_ws);
    if (err) {
        return err;
    }
    err = output_gsave(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
#else
    _kernel_oserror *err = output_gsave(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
#endif

    draw_matrix_ptr = matrix ? matrix : default_matrix;
    draw_offset_x = core_job_ws->origin[0] - core_job_ws->usersoffset[0];
    draw_offset_y = core_job_ws->origin[1] - core_job_ws->usersoffset[1];
    (void)flatness;
    return NULL;
}

/* Ignore special segments, close open subpaths, and treat gaps as lines. */
static _kernel_oserror *draw_outputpathforfill(const uint8_t *path,
                                              PDriverPDFGlobalWorkspace *ps_ws) {
    const uint8_t *p = path;
    uint32_t open = 0;

    for (;;) {
        uint8_t type = p[0];
        p += 4;

        if (type > DrawPath_Line) {
            return LookupSingle(core_ws_from_ps(ps_ws), &ErrorBlock_BadPathElement);
        }

        switch (type) {
        case DrawPath_End:
            if (open == 2) {
                _kernel_oserror *err = draw_closepath(ps_ws);
                if (err) {
                    return err;
                }
            }
            return NULL;
        case DrawPath_Continue:
            p = *(const uint8_t * const *)p;
            break;
        case DrawPath_Move:
        case DrawPath_SpecialMove: {
            if (open == 2) {
                _kernel_oserror *err = draw_closepath(ps_ws);
                if (err) {
                    return err;
                }
            }
            int32_t x = *(const int32_t *)p;
            int32_t y = *(const int32_t *)(p + 4);
            p += 8;
            open = type;
            if (open <= 2) {
                _kernel_oserror *err = draw_moveto(x, y, ps_ws);
                if (err) {
                    return err;
                }
            }
            break;
        }
        case DrawPath_CloseWithGap:
        case DrawPath_CloseWithLine: {
            if (open == 2) {
                _kernel_oserror *err = draw_closepath(ps_ws);
                if (err) {
                    return err;
                }
            }
            open = 0;
            break;
        }
        case DrawPath_Bezier: {
            if (open < 2) {
                return LookupSingle(core_ws_from_ps(ps_ws), &ErrorBlock_BadPathSequence);
            }
            if (open > 2) {
                p += 24;
                break;
            }

            int32_t x1 = *(const int32_t *)p;
            int32_t y1 = *(const int32_t *)(p + 4);
            p += 8;
            _kernel_oserror *err = draw_outputcoords(x1, y1, ps_ws);
            if (err) {
                return err;
            }

            int32_t x2 = *(const int32_t *)p;
            int32_t y2 = *(const int32_t *)(p + 4);
            p += 8;
            err = draw_outputcoords(x2, y2, ps_ws);
            if (err) {
                return err;
            }

            int32_t x3 = *(const int32_t *)p;
            int32_t y3 = *(const int32_t *)(p + 4);
            p += 8;
            err = draw_curveto(x3, y3, ps_ws);
            if (err) {
                return err;
            }
            break;
        }
        case DrawPath_Gap:
        case DrawPath_Line: {
            if (open < 2) {
                return LookupSingle(core_ws_from_ps(ps_ws), &ErrorBlock_BadPathSequence);
            }
            int32_t x = *(const int32_t *)p;
            int32_t y = *(const int32_t *)(p + 4);
            p += 8;
            if (open == 2) {
                _kernel_oserror *err = draw_lineto(x, y, ps_ws);
                if (err) {
                    return err;
                }
            }
            break;
        }
        default:
            return LookupSingle(core_ws_from_ps(ps_ws), &ErrorBlock_BadPathElement);
        }
    }
}

/* As draw_outputpathforfill, but fill each subpath as it completes. */
static _kernel_oserror *draw_outputbysubpaths(const uint8_t *path,
                                              PDriverPDFGlobalWorkspace *ps_ws)
{
    const uint8_t *p = path;
    uint32_t open = 0;

    for (;;) {
        uint8_t type = p[0];
        p += 4;

        if (type > DrawPath_Line) {
            return LookupSingle(core_ws_from_ps(ps_ws), &ErrorBlock_BadPathElement);
        }

        switch (type) {
        case DrawPath_End:
            if (open == 2) {
                _kernel_oserror *err = draw_closeandfillpath(ps_ws);
                if (err) {
                    return err;
                }
            }
            return NULL;
        case DrawPath_Continue:
            p = *(const uint8_t * const *)p;
            break;
        case DrawPath_Move:
        case DrawPath_SpecialMove: {
            if (open == 2) {
                _kernel_oserror *err = draw_closeandfillpath(ps_ws);
                if (err) {
                    return err;
                }
            }
            int32_t x = *(const int32_t *)p;
            int32_t y = *(const int32_t *)(p + 4);
            p += 8;
            open = type;
            if (open <= 2) {
                _kernel_oserror *err = draw_moveto(x, y, ps_ws);
                if (err) {
                    return err;
                }
            }
            break;
        }
        case DrawPath_CloseWithGap:
        case DrawPath_CloseWithLine: {
            if (open == 2) {
                _kernel_oserror *err = draw_closeandfillpath(ps_ws);
                if (err) {
                    return err;
                }
            }
            open = 0;
            break;
        }
        case DrawPath_Bezier: {
            if (open < 2) {
                return LookupSingle(core_ws_from_ps(ps_ws), &ErrorBlock_BadPathSequence);
            }
            if (open > 2) {
                p += 24;
                break;
            }

            int32_t x1 = *(const int32_t *)p;
            int32_t y1 = *(const int32_t *)(p + 4);
            p += 8;
            _kernel_oserror *err = draw_outputcoords(x1, y1, ps_ws);
            if (err) {
                return err;
            }

            int32_t x2 = *(const int32_t *)p;
            int32_t y2 = *(const int32_t *)(p + 4);
            p += 8;
            err = draw_outputcoords(x2, y2, ps_ws);
            if (err) {
                return err;
            }

            int32_t x3 = *(const int32_t *)p;
            int32_t y3 = *(const int32_t *)(p + 4);
            p += 8;
            err = draw_curveto(x3, y3, ps_ws);
            if (err) {
                return err;
            }
            break;
        }
        case DrawPath_Gap:
        case DrawPath_Line: {
            if (open < 2) {
                return LookupSingle(core_ws_from_ps(ps_ws), &ErrorBlock_BadPathSequence);
            }
            int32_t x = *(const int32_t *)p;
            int32_t y = *(const int32_t *)(p + 4);
            p += 8;
            if (open == 2) {
                _kernel_oserror *err = draw_lineto(x, y, ps_ws);
                if (err) {
                    return err;
                }
            }
            break;
        }
        default:
            return LookupSingle(core_ws_from_ps(ps_ws), &ErrorBlock_BadPathElement);
        }
    }
}

/* Output a path for stroking.
 * Closed strokes close open components; open strokes do not.
 * Gaps are treated as moves, which can require splitting a component
 * into multiple PostScript path components.
 */
static _kernel_oserror *draw_outputpathforstroke(const uint8_t *path,
                                                int close_open,
                                                PDriverPDFGlobalWorkspace *ps_ws) {
    const uint8_t *r1 = path;
    const uint8_t *gap_none = (const uint8_t *)(uintptr_t)0x80000000u;

    for (;;) {
        const uint8_t *r2 = NULL;
        const uint8_t *r3 = gap_none;
        int r5 = 0;

        for (;;) {
            uint8_t type = r1[0];
            r1 += 4;

            if (type > DrawPath_Line) {
                return LookupSingle(core_ws_from_ps(ps_ws), &ErrorBlock_BadPathElement);
            }

            switch (type) {
            case DrawPath_End:
                if (r2 == NULL) {
                    return NULL;
                }
                r1 -= 4;
                r5 = close_open;
                goto component_found;
            case DrawPath_Continue:
                r1 = *(const uint8_t * const *)r1;
                break;
            case DrawPath_Move:
            case DrawPath_SpecialMove:
                if (r2 != NULL) {
                    r1 -= 4;
                    r5 = close_open;
                    goto component_found;
                }
                r2 = r1 - 4;
                r1 += 8;
                r3 = gap_none;
                break;
            case DrawPath_CloseWithGap:
                if (r2 != NULL) {
                    r3 = r1 - 4;
                    r5 = 0;
                    goto component_found;
                }
                return LookupSingle(core_ws_from_ps(ps_ws), &ErrorBlock_BadPathSequence);
            case DrawPath_CloseWithLine:
                if (r2 == NULL) {
                    return LookupSingle(core_ws_from_ps(ps_ws), &ErrorBlock_BadPathSequence);
                }
                r5 = -1;
                goto component_found;
            case DrawPath_Bezier:
                if (r2 != NULL) {
                    r1 += 24;
                    break;
                }
                return LookupSingle(core_ws_from_ps(ps_ws), &ErrorBlock_BadPathSequence);
            case DrawPath_Gap:
                if (r2 != NULL) {
                    r3 = r1 - 4;
                    r1 += 8;
                    break;
                }
                return LookupSingle(core_ws_from_ps(ps_ws), &ErrorBlock_BadPathSequence);
            case DrawPath_Line:
                if (r2 != NULL) {
                    r1 += 8;
                    break;
                }
                return LookupSingle(core_ws_from_ps(ps_ws), &ErrorBlock_BadPathSequence);
            default:
                return LookupSingle(core_ws_from_ps(ps_ws), &ErrorBlock_BadPathElement);
            }
        }

component_found: {
            const uint8_t *r6 = (r3 != gap_none) ? r3 : r2;

            for (;;) {
                uint8_t type = r6[0];
                r6 += 4;

                if (type > DrawPath_Line) {
                    return LookupSingle(core_ws_from_ps(ps_ws), &ErrorBlock_BadPathElement);
                }

                switch (type) {
                case DrawPath_Continue:
                    r6 = *(const uint8_t * const *)r6;
                    break;
                case DrawPath_Move:
                case DrawPath_SpecialMove: {
                    int32_t x = *(const int32_t *)r6;
                    int32_t y = *(const int32_t *)(r6 + 4);
                    r6 += 8;
                    if ((r5 != 0) && (r3 != gap_none)) {
                        _kernel_oserror *err = draw_lineto(x, y, ps_ws);
                        if (err) {
                            return err;
                        }
                    } else {
                        _kernel_oserror *err = draw_moveto(x, y, ps_ws);
                        if (err) {
                            return err;
                        }
                    }
                    break;
                }
                case DrawPath_CloseWithGap:
                case DrawPath_CloseWithLine:
                    break;
                case DrawPath_Bezier: {
                    int32_t x1 = *(const int32_t *)r6;
                    int32_t y1 = *(const int32_t *)(r6 + 4);
                    r6 += 8;
                    _kernel_oserror *err = draw_outputcoords(x1, y1, ps_ws);
                    if (err) {
                        return err;
                    }

                    int32_t x2 = *(const int32_t *)r6;
                    int32_t y2 = *(const int32_t *)(r6 + 4);
                    r6 += 8;
                    err = draw_outputcoords(x2, y2, ps_ws);
                    if (err) {
                        return err;
                    }

                    int32_t x3 = *(const int32_t *)r6;
                    int32_t y3 = *(const int32_t *)(r6 + 4);
                    r6 += 8;
                    err = draw_curveto(x3, y3, ps_ws);
                    if (err) {
                        return err;
                    }
                    break;
                }
                case DrawPath_Gap: {
                    int32_t x = *(const int32_t *)r6;
                    int32_t y = *(const int32_t *)(r6 + 4);
                    r6 += 8;
                    _kernel_oserror *err = draw_moveto(x, y, ps_ws);
                    if (err) {
                        return err;
                    }
                    break;
                }
                case DrawPath_Line: {
                    int32_t x = *(const int32_t *)r6;
                    int32_t y = *(const int32_t *)(r6 + 4);
                    r6 += 8;
                    _kernel_oserror *err = draw_lineto(x, y, ps_ws);
                    if (err) {
                        return err;
                    }
                    break;
                }
                case DrawPath_End:
                    r6 = r1;
                    break;
                default:
                    return LookupSingle(core_ws_from_ps(ps_ws), &ErrorBlock_BadPathElement);
                }

                if (r6 == r1) {
                    if (r3 != gap_none) {
                        r6 = r2;
                    } else {
                        if (r5 != 0) {
                            _kernel_oserror *err = draw_closepath(ps_ws);
                            if (err) {
                                return err;
                            }
                        }
                        break;
                    }
                }

                if (r6 == r3) {
                    break;
                }
            }
        }
    }
}

static _kernel_oserror *draw_outputpathforopenstroke(const uint8_t *path,
                                                    PDriverPDFGlobalWorkspace *ps_ws) {
    return draw_outputpathforstroke(path, 0, ps_ws);
}

static _kernel_oserror *draw_outputpathforclosedstroke(const uint8_t *path,
                                                      PDriverPDFGlobalWorkspace *ps_ws) {
    return draw_outputpathforstroke(path, -1, ps_ws);
}

static _kernel_oserror *release_temp_rma_block(CoreGlobalWorkspace *core_ws) {
    if (!core_ws->temprmablock) {
        return NULL;
    }
    void *block = core_ws->temprmablock;
    core_ws->temprmablock = NULL;
    return XOS_Module(ModHandReason_Free, block, 0, NULL);
}

_kernel_oserror *draw_boundaryonly(const uint8_t *path,
                                  const int32_t *matrix,
                                  int32_t flatness,
                                  CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = draw_outputtransformandflatness(matrix, flatness,
                                                          core_ws);
    if (err) {
        return err;
    }
    err = draw_outputpathforclosedstroke(path, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_setlinewidth(0, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_stroke(ps_ws);
    if (err) {
        return err;
    }
    return output_grestore(ps_job_ws, ps_ws);
}

_kernel_oserror *draw_interiornobdry(const uint8_t *path,
                                    uint32_t flags,
                                    const int32_t *matrix,
                                    int32_t flatness,
                                    CoreGlobalWorkspace *core_ws) {
    return draw_interior(path, flags, matrix, flatness, core_ws);
}

_kernel_oserror *draw_interior(const uint8_t *path,
                              uint32_t flags,
                              const int32_t *matrix,
                              int32_t flatness,
                              CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = draw_outputtransformandflatness(matrix, flatness,
                                                          core_ws);
    if (err) {
        return err;
    }
    err = draw_outputpathforfill(path, ps_ws);
    if (err) {
        return err;
    }
    if ((flags & 2u) != 0) {
        err = pdf_fill_eo(ps_ws);
        if (err) {
            return err;
        }
    } else {
        err = pdf_fill(ps_ws);
        if (err) {
            return err;
        }
    }
    return output_grestore(ps_job_ws, ps_ws);
}

_kernel_oserror *draw_interiorwithbdry(const uint8_t *path,
                                      uint32_t flags,
                                      const int32_t *matrix,
                                      int32_t flatness,
                                      CoreGlobalWorkspace *core_ws) {
    _kernel_oserror *err = draw_interior(path, flags, matrix, flatness,
                                        core_ws);
    if (err) {
        return err;
    }
    return draw_boundaryonly(path, matrix, flatness, core_ws);
}

static int draw_stroke_is_easy(const uint32_t *cap_join) {
    const uint8_t *bytes = (const uint8_t *)cap_join;
    uint8_t cap1 = bytes[1];
    uint8_t cap2 = bytes[2];
    return (cap1 <= 2u) && (cap1 == cap2);
}

/* If both caps are the same and neither is triangular, we can output a
 * PostScript stroke directly. Otherwise, use Draw_ProcessPath to create
 * the outline and fill it.
 */
_kernel_oserror *draw_strokenobdry(const uint8_t *path,
                                  const int32_t *matrix,
                                  int32_t flatness,
                                  int32_t thickness,
                                  const uint32_t *cap_join,
                                  const uint32_t *dash,
                                  CoreGlobalWorkspace *core_ws) {
    return draw_stroke(path, matrix, flatness, thickness, cap_join, dash,
                       core_ws);
}

_kernel_oserror *draw_strokewithbdry(const uint8_t *path,
                                    const int32_t *matrix,
                                    int32_t flatness,
                                    int32_t thickness,
                                    const uint32_t *cap_join,
                                    const uint32_t *dash,
                                    CoreGlobalWorkspace *core_ws) {
    return draw_stroke(path, matrix, flatness, thickness, cap_join, dash,
                       core_ws);
}

_kernel_oserror *draw_stroke(const uint8_t *path,
                            const int32_t *matrix,
                            int32_t flatness,
                            int32_t thickness,
                            const uint32_t *cap_join,
                            const uint32_t *dash,
                            CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    if (!draw_stroke_is_easy(cap_join)) {
#if PSFreeFlatness
        if (flatness == 0) {
            flatness = 0x200;
        }
        flatness >>= 2;
        if (flatness < 2) {
            flatness = 2;
        }
#endif

        uint32_t size = 0;
        _kernel_oserror *err = XDraw_ProcessPath(path,
                                                ProcessPath_Flatten + ProcessPath_Thicken,
                                                NULL,
                                                (uint32_t)flatness,
                                                DrawSpec_Count,
                                                &size);
        if (err) {
            return err;
        }

        void *block = NULL;
        err = XOS_Module(ModHandReason_Claim, NULL, size, &block);
        if (err) {
            return err;
        }
        core_ws->temprmablock = block;

        uint32_t *header = (uint32_t *)block;
        header[0] = 0;
        header[1] = size - 8;

        err = XDraw_ProcessPath(path,
                                ProcessPath_Flatten + ProcessPath_Thicken,
                                NULL,
                                (uint32_t)flatness,
                                (uint32_t)(uintptr_t)block,
                                NULL);
        if (err) {
            _kernel_oserror *release_err = release_temp_rma_block(core_ws);
            return release_err ? release_err : err;
        }

        err = draw_outputtransformandflatness(matrix, flatness,
                                              core_ws);
        if (err) {
            _kernel_oserror *release_err = release_temp_rma_block(core_ws);
            return release_err ? release_err : err;
        }

        err = draw_outputbysubpaths((const uint8_t *)block, ps_ws);
        if (err) {
            _kernel_oserror *release_err = release_temp_rma_block(core_ws);
            return release_err ? release_err : err;
        }

        err = output_grestore(ps_job_ws, ps_ws);
        if (err) {
            _kernel_oserror *release_err = release_temp_rma_block(core_ws);
            return release_err ? release_err : err;
        }

        _kernel_oserror *release_err = release_temp_rma_block(core_ws);
        return release_err ? release_err : NULL;
    }

    _kernel_oserror *err = draw_outputtransformandflatness(matrix, flatness,
                                                          core_ws);
    if (err) {
        return err;
    }
    err = draw_outputpathforopenstroke(path, ps_ws);
    if (err) {
        return err;
    }
    err = draw_outputdashpattern(dash, ps_ws);
    if (err) {
        return err;
    }
    err = draw_outputcapandjoin(cap_join, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_setlinewidth(thickness, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_stroke(ps_ws);
    if (err) {
        return err;
    }
    return output_grestore(ps_job_ws, ps_ws);
}

_kernel_oserror *draw_thinstroke(const uint8_t *path,
                                const int32_t *matrix,
                                int32_t flatness,
                                const uint32_t *dash,
                                CoreGlobalWorkspace *core_ws) {
    CoreJobWorkspace *core_job_ws = core_ws->currentws;
    PDriverPDFJobWorkspace *ps_job_ws = (PDriverPDFJobWorkspace *)core_job_ws;
    PDriverPDFGlobalWorkspace *ps_ws = (PDriverPDFGlobalWorkspace *)core_ws;
    _kernel_oserror *err = draw_outputtransformandflatness(matrix, flatness,
                                                          core_ws);
    if (err) {
        return err;
    }
    err = draw_outputpathforopenstroke(path, ps_ws);
    if (err) {
        return err;
    }
    err = draw_outputdashpattern(dash, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_setlinewidth(0, ps_ws);
    if (err) {
        return err;
    }
    err = pdf_stroke(ps_ws);
    if (err) {
        return err;
    }
    return output_grestore(ps_job_ws, ps_ws);
}
