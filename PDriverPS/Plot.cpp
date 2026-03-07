#include "Core/PDriver.h"
#include "Plot.h"

#include "Colour.h"
#include "PDriverPS.h"
#include "Private.h"

#include "Core/Job.h"
#include "Core/Workspace.h"

#include <stddef.h>

static _kernel_oserror *plot_setup2points(int32_t handle,
                                         int32_t x2, int32_t y2,
                                         int32_t x1, int32_t y1,
                                         CoreWS& ws) {
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = nullptr;
#if PSCoordSpeedUps
    err = ensure_OScoords(*ps_job_ws, psWS);
    if (err) {
        return err;
    }
    err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif

    err = output_coordpair(x2, y2, psWS);
    if (err) {
        return err;
    }
    return output_coordpair(x1, y1, psWS);
}

static _kernel_oserror *plot_setup3points(int32_t handle,
                                         int32_t x2, int32_t y2,
                                         int32_t x1, int32_t y1,
                                         int32_t x0, int32_t y0,
                                         CoreWS& ws) {
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = nullptr;
#if PSCoordSpeedUps
    err = ensure_OScoords(*ps_job_ws, psWS);
    if (err) {
        return err;
    }
    err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif

    err = output_coordpair(x2, y2, psWS);
    if (err) {
        return err;
    }
    err = output_coordpair(x1, y1, psWS);
    if (err) {
        return err;
    }
    return output_coordpair(x0, y0, psWS);
}

static _kernel_oserror *plot_setupcircle(int32_t handle,
                                        int32_t x2, int32_t y2,
                                        int32_t x1, int32_t y1,
                                        CoreWS& ws) {
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = nullptr;
#if PSCoordSpeedUps
    err = ensure_OScoords(*ps_job_ws, psWS);
    if (err) {
        return err;
    }
    err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif

    err = output_coordpair(x1, y1, psWS);
    if (err) {
        return err;
    }
    return output_coordpair(x2 - x1, y2 - y1, psWS);
}

static _kernel_oserror *plot_setuparc(int32_t handle,
                                     int32_t x2, int32_t y2,
                                     int32_t x1, int32_t y1,
                                     int32_t x0, int32_t y0,
                                     CoreWS& ws) {
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = nullptr;
#if PSCoordSpeedUps
    err = ensure_OScoords(*ps_job_ws, psWS);
    if (err) {
        return err;
    }
    err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif

    err = output_coordpair(x0, y0, psWS);
    if (err) {
        return err;
    }
    err = output_coordpair(x2 - x0, y2 - y0, psWS);
    if (err) {
        return err;
    }
    return output_coordpair(x1 - x0, y1 - y0, psWS);
}

static _kernel_oserror *plot_setupellipse(int32_t handle,
                                         int32_t x2, int32_t y2,
                                         int32_t x1, int32_t y1,
                                         int32_t x0, int32_t y0,
                                         CoreWS& ws) {
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = nullptr;
#if PSCoordSpeedUps
    err = ensure_OScoords(*ps_job_ws, psWS);
    if (err) {
        return err;
    }
    err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif

    err = output_numberspace(x1 - x0, psWS);
    if (err) {
        return err;
    }
    err = output_coordpair(x2 - x0, y2 - y0, psWS);
    if (err) {
        return err;
    }
    return output_coordpair(x0, y0, psWS);
}

static _kernel_oserror *plot_line_common(int32_t handle,
                                        int32_t x2, int32_t y2,
                                        int32_t x1, int32_t y1,
                                        CoreWS& ws) {
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = plot_setup2points(handle, x2, y2, x1, y1,
                                            ws);
    if (err) {
        return err;
    }
    return output_immstring("Li\n", psWS);
}

_kernel_oserror *plot_linebothends(int32_t handle,
                                  int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreWS& ws) {
    (void)x0;
    (void)y0;
    return plot_line_common(handle, x2, y2, x1, y1, ws);
}

_kernel_oserror *plot_linestartonly(int32_t handle,
                                   int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreWS& ws) {
    (void)x0;
    (void)y0;
    return plot_line_common(handle, x2, y2, x1, y1, ws);
}

_kernel_oserror *plot_lineendonly(int32_t handle,
                                 int32_t x2, int32_t y2,
                                 int32_t x1, int32_t y1,
                                 int32_t x0, int32_t y0,
                                 CoreWS& ws) {
    (void)x0;
    (void)y0;
    return plot_line_common(handle, x2, y2, x1, y1, ws);
}

_kernel_oserror *plot_linenoends(int32_t handle,
                                int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreWS& ws) {
    (void)x0;
    (void)y0;
    return plot_line_common(handle, x2, y2, x1, y1, ws);
}

_kernel_oserror *plot_line(int32_t handle,
                          int32_t x2, int32_t y2,
                          int32_t x1, int32_t y1,
                          int32_t x0, int32_t y0,
                          CoreWS& ws) {
    (void)x0;
    (void)y0;
    return plot_line_common(handle, x2, y2, x1, y1, ws);
}

#if defined(RealDottedLines) && RealDottedLines
_kernel_oserror *plot_dottedbothends(int32_t handle,
                                    int32_t x2, int32_t y2,
                                    int32_t x1, int32_t y1,
                                    int32_t x0, int32_t y0,
                                    CoreWS& ws) {
    (void)handle;
    (void)x2;
    (void)y2;
    (void)x1;
    (void)y1;
    (void)x0;
    (void)y0;
    (void)ws;
    return nullptr;
}

_kernel_oserror *plot_dottedstartonly(int32_t handle,
                                     int32_t x2, int32_t y2,
                                     int32_t x1, int32_t y1,
                                     int32_t x0, int32_t y0,
                                     CoreWS& ws) {
    return plot_dottedbothends(handle, x2, y2, x1, y1, x0, y0,
                               ws);
}

_kernel_oserror *plot_dottedendonly(int32_t handle,
                                   int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreWS& ws) {
    return plot_dottedbothends(handle, x2, y2, x1, y1, x0, y0,
                               ws);
}

_kernel_oserror *plot_dottednoends(int32_t handle,
                                  int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreWS& ws) {
    return plot_dottedbothends(handle, x2, y2, x1, y1, x0, y0,
                               ws);
}

_kernel_oserror *plot_dotted(int32_t handle,
                            int32_t x2, int32_t y2,
                            int32_t x1, int32_t y1,
                            int32_t x0, int32_t y0,
                            CoreWS& ws) {
    return plot_dottedbothends(handle, x2, y2, x1, y1, x0, y0,
                               ws);
}
#endif

_kernel_oserror *plot_point(int32_t handle,
                           int32_t x2, int32_t y2,
                           int32_t x1, int32_t y1,
                           int32_t x0, int32_t y0,
                           CoreWS& ws) {
    (void)x1;
    (void)y1;
    (void)x0;
    (void)y0;

    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = nullptr;
#if PSCoordSpeedUps
    err = ensure_OScoords(*ps_job_ws, psWS);
    if (err) {
        return err;
    }
    err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif

    err = output_coordpair(x2, y2, psWS);
    if (err) {
        return err;
    }
    return output_immstring("Pt\n", psWS);
}

_kernel_oserror *plot_triangle(int32_t handle,
                              int32_t x2, int32_t y2,
                              int32_t x1, int32_t y1,
                              int32_t x0, int32_t y0,
                              CoreWS& ws) {
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = plot_setup3points(handle, x2, y2, x1, y1, x0, y0,
                                            ws);
    if (err) {
        return err;
    }
    return output_immstring("Tr\n", psWS);
}

_kernel_oserror *plot_rectangle(int32_t handle,
                               int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreWS& ws) {
    (void)x0;
    (void)y0;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = plot_setup2points(handle, x2, y2, x1, y1,
                                            ws);
    if (err) {
        return err;
    }
    return output_immstring("Rc\n", psWS);
}

_kernel_oserror *plot_parallelogram(int32_t handle,
                                   int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreWS& ws) {
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = plot_setup3points(handle, x2, y2, x1, y1, x0, y0,
                                            ws);
    if (err) {
        return err;
    }
    return output_immstring("Pr\n", psWS);
}

_kernel_oserror *plot_strokecircle(int32_t handle,
                                  int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreWS& ws) {
    (void)x0;
    (void)y0;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = plot_setupcircle(handle, x2, y2, x1, y1,
                                           ws);
    if (err) {
        return err;
    }
    return output_immstring("CS\n", psWS);
}

_kernel_oserror *plot_fillcircle(int32_t handle,
                                int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreWS& ws) {
    (void)x0;
    (void)y0;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = plot_setupcircle(handle, x2, y2, x1, y1,
                                           ws);
    if (err) {
        return err;
    }
    return output_immstring("CF\n", psWS);
}

_kernel_oserror *plot_strokearc(int32_t handle,
                               int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreWS& ws) {
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = plot_setuparc(handle, x2, y2, x1, y1, x0, y0,
                                        ws);
    if (err) {
        return err;
    }
    return output_immstring("Ac\n", psWS);
}

_kernel_oserror *plot_fillchord(int32_t handle,
                               int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreWS& ws) {
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = plot_setuparc(handle, x2, y2, x1, y1, x0, y0,
                                        ws);
    if (err) {
        return err;
    }
    return output_immstring("Cd\n", psWS);
}

_kernel_oserror *plot_fillsector(int32_t handle,
                                int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreWS& ws) {
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = plot_setuparc(handle, x2, y2, x1, y1, x0, y0,
                                        ws);
    if (err) {
        return err;
    }
    return output_immstring("Sc\n", psWS);
}

_kernel_oserror *plot_strokeellipse(int32_t handle,
                                   int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreWS& ws) {
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = plot_setupellipse(handle, x2, y2, x1, y1, x0, y0,
                                            ws);
    if (err) {
        return err;
    }
    return output_immstring("ES\n", psWS);
}

_kernel_oserror *plot_fillellipse(int32_t handle,
                                 int32_t x2, int32_t y2,
                                 int32_t x1, int32_t y1,
                                 int32_t x0, int32_t y0,
                                 CoreWS& ws) {
    PDriverWS& psWS = *(PDriverWS *)&ws;
    _kernel_oserror *err = plot_setupellipse(handle, x2, y2, x1, y1, x0, y0,
                                            ws);
    if (err) {
        return err;
    }
    return output_immstring("EF\n", psWS);
}

_kernel_oserror *plot_fillclipbox(int32_t handle,
                                 CoreWS& ws) {
    PDriverWS& psWS = *(PDriverWS *)&ws;
#if PSCoordSpeedUps
    _kernel_oserror *err = colour_ensure(ws);
    if (err) {
        return err;
    }
#endif
    return output_immstring("CP fill\n", psWS);
}
