#include "Core/PDriver.h"
#include "Plot.h"

#include "Colour.h"
#include "PDriverPS.h"
#define PDRIVERPS_PRIVATE_NO_COMPAT_MACROS
#include "Private.h"

#include "Core/Job.h"
#include "Core/Workspace.h"

#include <stddef.h>

static _kernel_oserror *plot_setup2points(int32_t handle,
                                         int32_t x2, int32_t y2,
                                         int32_t x1, int32_t y1,
                                         CoreGlobalWorkspace *core_ws) {
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_ws->currentws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;
#if PSCoordSpeedUps
    err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
    err = colour_ensure(core_ws);
    if (err) {
        return err;
    }
#endif

    err = output_coordpair(x2, y2, ps_ws);
    if (err) {
        return err;
    }
    return output_coordpair(x1, y1, ps_ws);
}

static _kernel_oserror *plot_setup3points(int32_t handle,
                                         int32_t x2, int32_t y2,
                                         int32_t x1, int32_t y1,
                                         int32_t x0, int32_t y0,
                                         CoreGlobalWorkspace *core_ws) {
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_ws->currentws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;
#if PSCoordSpeedUps
    err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
    err = colour_ensure(core_ws);
    if (err) {
        return err;
    }
#endif

    err = output_coordpair(x2, y2, ps_ws);
    if (err) {
        return err;
    }
    err = output_coordpair(x1, y1, ps_ws);
    if (err) {
        return err;
    }
    return output_coordpair(x0, y0, ps_ws);
}

static _kernel_oserror *plot_setupcircle(int32_t handle,
                                        int32_t x2, int32_t y2,
                                        int32_t x1, int32_t y1,
                                        CoreGlobalWorkspace *core_ws) {
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_ws->currentws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;
#if PSCoordSpeedUps
    err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
    err = colour_ensure(core_ws);
    if (err) {
        return err;
    }
#endif

    err = output_coordpair(x1, y1, ps_ws);
    if (err) {
        return err;
    }
    return output_coordpair(x2 - x1, y2 - y1, ps_ws);
}

static _kernel_oserror *plot_setuparc(int32_t handle,
                                     int32_t x2, int32_t y2,
                                     int32_t x1, int32_t y1,
                                     int32_t x0, int32_t y0,
                                     CoreGlobalWorkspace *core_ws) {
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_ws->currentws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;
#if PSCoordSpeedUps
    err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
    err = colour_ensure(core_ws);
    if (err) {
        return err;
    }
#endif

    err = output_coordpair(x0, y0, ps_ws);
    if (err) {
        return err;
    }
    err = output_coordpair(x2 - x0, y2 - y0, ps_ws);
    if (err) {
        return err;
    }
    return output_coordpair(x1 - x0, y1 - y0, ps_ws);
}

static _kernel_oserror *plot_setupellipse(int32_t handle,
                                         int32_t x2, int32_t y2,
                                         int32_t x1, int32_t y1,
                                         int32_t x0, int32_t y0,
                                         CoreGlobalWorkspace *core_ws) {
    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_ws->currentws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;
#if PSCoordSpeedUps
    err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
    err = colour_ensure(core_ws);
    if (err) {
        return err;
    }
#endif

    err = output_numberspace(x1 - x0, ps_ws);
    if (err) {
        return err;
    }
    err = output_coordpair(x2 - x0, y2 - y0, ps_ws);
    if (err) {
        return err;
    }
    return output_coordpair(x0, y0, ps_ws);
}

static _kernel_oserror *plot_line_common(int32_t handle,
                                        int32_t x2, int32_t y2,
                                        int32_t x1, int32_t y1,
                                        CoreGlobalWorkspace *core_ws) {
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setup2points(handle, x2, y2, x1, y1,
                                            core_ws);
    if (err) {
        return err;
    }
    return output_immstring("Li\n", ps_ws);
}

_kernel_oserror *plot_linebothends(int32_t handle,
                                  int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    return plot_line_common(handle, x2, y2, x1, y1, core_ws);
}

_kernel_oserror *plot_linestartonly(int32_t handle,
                                   int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    return plot_line_common(handle, x2, y2, x1, y1, core_ws);
}

_kernel_oserror *plot_lineendonly(int32_t handle,
                                 int32_t x2, int32_t y2,
                                 int32_t x1, int32_t y1,
                                 int32_t x0, int32_t y0,
                                 CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    return plot_line_common(handle, x2, y2, x1, y1, core_ws);
}

_kernel_oserror *plot_linenoends(int32_t handle,
                                int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    return plot_line_common(handle, x2, y2, x1, y1, core_ws);
}

_kernel_oserror *plot_line(int32_t handle,
                          int32_t x2, int32_t y2,
                          int32_t x1, int32_t y1,
                          int32_t x0, int32_t y0,
                          CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    return plot_line_common(handle, x2, y2, x1, y1, core_ws);
}

#if defined(RealDottedLines) && RealDottedLines
_kernel_oserror *plot_dottedbothends(int32_t handle,
                                    int32_t x2, int32_t y2,
                                    int32_t x1, int32_t y1,
                                    int32_t x0, int32_t y0,
                                    CoreGlobalWorkspace *core_ws) {
    (void)handle;
    (void)x2;
    (void)y2;
    (void)x1;
    (void)y1;
    (void)x0;
    (void)y0;
    (void)core_ws;
    return NULL;
}

_kernel_oserror *plot_dottedstartonly(int32_t handle,
                                     int32_t x2, int32_t y2,
                                     int32_t x1, int32_t y1,
                                     int32_t x0, int32_t y0,
                                     CoreGlobalWorkspace *core_ws) {
    return plot_dottedbothends(handle, x2, y2, x1, y1, x0, y0,
                               core_ws);
}

_kernel_oserror *plot_dottedendonly(int32_t handle,
                                   int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreGlobalWorkspace *core_ws) {
    return plot_dottedbothends(handle, x2, y2, x1, y1, x0, y0,
                               core_ws);
}

_kernel_oserror *plot_dottednoends(int32_t handle,
                                  int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreGlobalWorkspace *core_ws) {
    return plot_dottedbothends(handle, x2, y2, x1, y1, x0, y0,
                               core_ws);
}

_kernel_oserror *plot_dotted(int32_t handle,
                            int32_t x2, int32_t y2,
                            int32_t x1, int32_t y1,
                            int32_t x0, int32_t y0,
                            CoreGlobalWorkspace *core_ws) {
    return plot_dottedbothends(handle, x2, y2, x1, y1, x0, y0,
                               core_ws);
}
#endif

_kernel_oserror *plot_point(int32_t handle,
                           int32_t x2, int32_t y2,
                           int32_t x1, int32_t y1,
                           int32_t x0, int32_t y0,
                           CoreGlobalWorkspace *core_ws) {
    (void)x1;
    (void)y1;
    (void)x0;
    (void)y0;

    PDriverPSJobWorkspace *ps_job_ws = (PDriverPSJobWorkspace *)core_ws->currentws;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = NULL;
#if PSCoordSpeedUps
    err = ensure_OScoords(ps_job_ws, ps_ws);
    if (err) {
        return err;
    }
    err = colour_ensure(core_ws);
    if (err) {
        return err;
    }
#endif

    err = output_coordpair(x2, y2, ps_ws);
    if (err) {
        return err;
    }
    return output_immstring("Pt\n", ps_ws);
}

_kernel_oserror *plot_triangle(int32_t handle,
                              int32_t x2, int32_t y2,
                              int32_t x1, int32_t y1,
                              int32_t x0, int32_t y0,
                              CoreGlobalWorkspace *core_ws) {
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setup3points(handle, x2, y2, x1, y1, x0, y0,
                                            core_ws);
    if (err) {
        return err;
    }
    return output_immstring("Tr\n", ps_ws);
}

_kernel_oserror *plot_rectangle(int32_t handle,
                               int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setup2points(handle, x2, y2, x1, y1,
                                            core_ws);
    if (err) {
        return err;
    }
    return output_immstring("Rc\n", ps_ws);
}

_kernel_oserror *plot_parallelogram(int32_t handle,
                                   int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreGlobalWorkspace *core_ws) {
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setup3points(handle, x2, y2, x1, y1, x0, y0,
                                            core_ws);
    if (err) {
        return err;
    }
    return output_immstring("Pr\n", ps_ws);
}

_kernel_oserror *plot_strokecircle(int32_t handle,
                                  int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setupcircle(handle, x2, y2, x1, y1,
                                           core_ws);
    if (err) {
        return err;
    }
    return output_immstring("CS\n", ps_ws);
}

_kernel_oserror *plot_fillcircle(int32_t handle,
                                int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreGlobalWorkspace *core_ws) {
    (void)x0;
    (void)y0;
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setupcircle(handle, x2, y2, x1, y1,
                                           core_ws);
    if (err) {
        return err;
    }
    return output_immstring("CF\n", ps_ws);
}

_kernel_oserror *plot_strokearc(int32_t handle,
                               int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreGlobalWorkspace *core_ws) {
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setuparc(handle, x2, y2, x1, y1, x0, y0,
                                        core_ws);
    if (err) {
        return err;
    }
    return output_immstring("Ac\n", ps_ws);
}

_kernel_oserror *plot_fillchord(int32_t handle,
                               int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreGlobalWorkspace *core_ws) {
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setuparc(handle, x2, y2, x1, y1, x0, y0,
                                        core_ws);
    if (err) {
        return err;
    }
    return output_immstring("Cd\n", ps_ws);
}

_kernel_oserror *plot_fillsector(int32_t handle,
                                int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreGlobalWorkspace *core_ws) {
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setuparc(handle, x2, y2, x1, y1, x0, y0,
                                        core_ws);
    if (err) {
        return err;
    }
    return output_immstring("Sc\n", ps_ws);
}

_kernel_oserror *plot_strokeellipse(int32_t handle,
                                   int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreGlobalWorkspace *core_ws) {
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setupellipse(handle, x2, y2, x1, y1, x0, y0,
                                            core_ws);
    if (err) {
        return err;
    }
    return output_immstring("ES\n", ps_ws);
}

_kernel_oserror *plot_fillellipse(int32_t handle,
                                 int32_t x2, int32_t y2,
                                 int32_t x1, int32_t y1,
                                 int32_t x0, int32_t y0,
                                 CoreGlobalWorkspace *core_ws) {
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
    _kernel_oserror *err = plot_setupellipse(handle, x2, y2, x1, y1, x0, y0,
                                            core_ws);
    if (err) {
        return err;
    }
    return output_immstring("EF\n", ps_ws);
}

_kernel_oserror *plot_fillclipbox(int32_t handle,
                                 CoreGlobalWorkspace *core_ws) {
    PDriverPSGlobalWorkspace *ps_ws = (PDriverPSGlobalWorkspace *)core_ws;
#if PSCoordSpeedUps
    _kernel_oserror *err = colour_ensure(core_ws);
    if (err) {
        return err;
    }
#endif
    return output_immstring("CP fill\n", ps_ws);
}
