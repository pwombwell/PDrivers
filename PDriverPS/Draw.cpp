#include "Core/PDriver.h"

#include "Colour.h"
#include "PDriverPS.h"
#include "Private.h"

#include "Core/Draw.h"
#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include "RLib/OS/Error.h"
#include "RLibX/Draw.h"
#include "RLibX/Utils/ScopedPtr.h"

#include <stddef.h>

/* Draw call handling routines for the PostScript printer driver. */

static inline CoreWS& ws_from_ps(PDriverWS& psWS)
{
    return *(CoreWS *)&psWS;
}

static Draw::Point draw_readpoint(const Draw::PathComponent*& path)
{
    Draw::Point point(path[0].unit(), path[1].unit());
    path += 2;
    return point;
}

static void draw_skippoint(const Draw::PathComponent*& path)
{
    path += 2;
}

static void draw_skipbezier(const Draw::PathComponent*& path)
{
    path += 6;
}

static bool draw_has_subpath(Draw::DrawOp open)
{
    return open >= Draw::DrawOp_Move;
}

static bool draw_should_output_subpath(Draw::DrawOp open)
{
    return open == Draw::DrawOp_Move;
}

#if PSDebugEscapes
static MyError readescapestate(int *escaped) {
    MyError err = XOS_ReadEscapeState(escaped);
    if (!err) {
        volatile uint32_t *debug_ptr = (volatile uint32_t *)(uintptr_t)0x100000;
        *debug_ptr = (*escaped) ? 1u : 0u;
    }
    return err;
}
#endif

static MyError draw_check_escape(void) {
    int escaped = 0;
#if PSDebugEscapes
    MyError err = readescapestate(&escaped);
#else
    MyError err = XOS_ReadEscapeState(&escaped);
#endif
    if (err)
        return err;

    if (escaped)
        return ErrorBlock_Escape;

    return nullptr;
}

static MyError draw_outputcoords(Draw::Point p, PDriverWS& psWS)
{
    return output_coordpair(p, psWS);
}

static MyError draw_moveto(Draw::Point p, PDriverWS& psWS)
{
    MyError err = draw_outputcoords(p, psWS);
    if (err) {
        return err;
    }
    err = output_immstring("M\n", psWS);
    if (err) {
        return err;
    }
    return draw_check_escape();
}

static MyError draw_lineto(Draw::Point p, PDriverWS& psWS)
{
    MyError err = draw_outputcoords(p, psWS);
    if (err) {
        return err;
    }
    err = output_immstring("L\n", psWS);
    if (err) {
        return err;
    }
    return draw_check_escape();
}

static MyError draw_curveto(Draw::Point p, PDriverWS& psWS)
{
    MyError err = draw_outputcoords(p, psWS);
    if (err)
        return err;

    if ((err = output_immstring("B\n", psWS)) != nullptr)
        return err;

    return draw_check_escape();
}

static MyError draw_bezierto(const Draw::PathComponent*& path, PDriverWS& psWS)
{
    MyError err = draw_outputcoords(draw_readpoint(path), psWS);
    if (err)
        return err;

    err = draw_outputcoords(draw_readpoint(path), psWS);
    if (err)
        return err;

    return draw_curveto(draw_readpoint(path), psWS);
}

static MyError draw_closepath(PDriverWS& psWS)
{
    MyError err = output_immstring("Cl\n", psWS);
    if (err) {
        return err;
    }
    return draw_check_escape();
}

static MyError draw_closeandfillpath(PDriverWS& psWS)
{
    MyError err = output_immstring("Cl fill\n", psWS);
    if (err) {
        return err;
    }
    return draw_check_escape();
}

/* Output the dash pattern pointed to by dash. */
static MyError draw_outputdashpattern(const Draw::DashPattern* dash,
                                               PDriverWS& psWS)
{
    if (dash == nullptr) {
        return nullptr;
    }

    MyError err = output_immstring("[ ", psWS);
    if (err) {
        return err;
    }

    uint32_t count = dash->elementCount();
    for (uint32_t i = 0; i < count; ++i) {
        err = output_numberspace(dash->element(i).raw(), psWS);
        if (err) {
            return err;
        }
    }

    err = output_immstring("] ", psWS);
    if (err) {
        return err;
    }

    err = output_numberspace(dash->startOffset().raw(), psWS);
    if (err) {
        return err;
    }

    return output_immstring("setdash\n", psWS);
}

/* Output the cap and join specification. */
static MyError draw_outputcapandjoin(const Draw::CapJoin* capJoin,
                                             PDriverWS& psWS)
{
    MyError err = output_coordpair((int32_t)capJoin->joinStyle(),
                                   (int32_t)capJoin->startCapStyle(),
                                   psWS);
    if (err) {
        return err;
    }
    err = output_numberspace(capJoin->miterLimit().raw(), psWS);
    if (err) {
        return err;
    }
    return output_immstring("CJ\n", psWS);
}

/* Output the Draw transformation (matrix then origin-usersoffset) and flatness.
 * A "gsave" is emitted first.
 */
static MyError draw_outputtransformandflatness(const Draw::Matrix *matrix,
                                                       int32_t flatness,
                                                       CoreWS& ws)
{
    MyError err;

    CoreJobWS *core_job_ws = ws.currentws;
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;

#if PSCoordSpeedUps
    if ((err = ensure_OScoords(*ps_job_ws, psWS)) != nullptr)
        return err;
    if ((err = colour_ensure(ws)) != nullptr)
        return err;
#endif

    if ((err = output_gsave(*ps_job_ws, psWS)) != nullptr)
        return err;

    Draw::Matrix defaultMatrix = Draw::Matrix::identity();
    const Draw::Matrix& drawMatrix = matrix ? *matrix : defaultMatrix;

    if ((err = output_numberspace(drawMatrix.a.raw(), psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(drawMatrix.b.raw(), psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(drawMatrix.c.raw(), psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(drawMatrix.d.raw(), psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(drawMatrix.e.raw(), psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(drawMatrix.f.raw(), psWS)) != nullptr)
        return err;

    Offset<OS::Unit> t = core_job_ws->origin - core_job_ws->usersoffset;
    err = output_coordpair(t, psWS);
    if (err) {
        return err;
    }
    err = output_immstring("T DM\n", psWS);
    if (err) {
        return err;
    }

#if !PSFreeFlatness
    if (flatness == 0) {
        flatness = 0x200;
    }
    err = output_numberspace(flatness, psWS);
    if (err) {
        return err;
    }
    err = output_immstring("DF\n", psWS);
    if (err) {
        return err;
    }
#else
    (void)flatness;
#endif

    return nullptr;
}

/* Ignore special segments, close open subpaths, and treat gaps as lines. */
static MyError draw_outputpathforfill(const Draw::PathComponent* path,
                                              PDriverWS& psWS)
{
    const Draw::PathComponent* p = path;
    Draw::DrawOp open = Draw::DrawOp_End;

    for (;;) {
        Draw::DrawOp op = p->op();
        p++;

        if (op > Draw::DrawOp_Line)
            return psWS.messages.lookupSingle(ErrorBlock_BadPathElement);

        switch (op) {
        case Draw::DrawOp_End:
            if (draw_should_output_subpath(open)) {
                MyError err = draw_closepath(psWS);
                if (err) {
                    return err;
                }
            }
            return nullptr;
        case Draw::DrawOp_ContinueAt:
            p = p->continuation();
            break;
        case Draw::DrawOp_Move:
        case Draw::DrawOp_MoveInternal: {
            if (draw_should_output_subpath(open)) {
                MyError err = draw_closepath(psWS);
                if (err) {
                    return err;
                }
            }

            Draw::Point point = draw_readpoint(p);

            open = op;
            if (draw_should_output_subpath(open)) {
                MyError err = draw_moveto(point, psWS);
                if (err) {
                    return err;
                }
            }
            break;
        }
        case Draw::DrawOp_CloseWithGap:
        case Draw::DrawOp_CloseWithLine: {
            if (draw_should_output_subpath(open)) {
                MyError err = draw_closepath(psWS);
                if (err) {
                    return err;
                }
            }
            open = Draw::DrawOp_End;
            break;
        }
        case Draw::DrawOp_Bezier: {
            if (!draw_has_subpath(open)) {
                return psWS.messages.lookupSingle(ErrorBlock_BadPathSequence);
            }
            if (open > Draw::DrawOp_Move) {
                draw_skipbezier(p);
                break;
            }

            MyError err = draw_bezierto(p, psWS);
            if (err) {
                return err;
            }
            break;
        }
        case Draw::DrawOp_Gap:
        case Draw::DrawOp_Line: {
            if (!draw_has_subpath(open)) {
                return psWS.messages.lookupSingle(ErrorBlock_BadPathSequence);
            }
            Draw::Point point = draw_readpoint(p);
            if (draw_should_output_subpath(open)) {
                MyError err = draw_lineto(point, psWS);
                if (err) {
                    return err;
                }
            }
            break;
        }
        default:
            return psWS.messages.lookupSingle(ErrorBlock_BadPathElement);
        }
    }
}

/* As draw_outputpathforfill, but fill each subpath as it completes. */
static MyError draw_outputbysubpaths(const Draw::PathComponent* path, PDriverWS& psWS)
{
    const Draw::PathComponent* p = path;
    Draw::DrawOp open = Draw::DrawOp_End;

    for (;;) {
        Draw::DrawOp op = p->op();
        p++;

        if (op > Draw::DrawOp_Line) {
            return psWS.messages.lookupSingle(ErrorBlock_BadPathElement);
        }

        switch (op) {
        case Draw::DrawOp_End:
            if (draw_should_output_subpath(open)) {
                MyError err = draw_closeandfillpath(psWS);
                if (err) {
                    return err;
                }
            }
            return nullptr;
        case Draw::DrawOp_ContinueAt:
            p = p->continuation();
            break;
        case Draw::DrawOp_Move:
        case Draw::DrawOp_MoveInternal: {
            if (draw_should_output_subpath(open)) {
                MyError err = draw_closeandfillpath(psWS);
                if (err) {
                    return err;
                }
            }
            Draw::Point point = draw_readpoint(p);
            open = op;
            if (draw_should_output_subpath(open)) {
                MyError err = draw_moveto(point, psWS);
                if (err) {
                    return err;
                }
            }
            break;
        }
        case Draw::DrawOp_CloseWithGap:
        case Draw::DrawOp_CloseWithLine: {
            if (draw_should_output_subpath(open)) {
                MyError err = draw_closeandfillpath(psWS);
                if (err) {
                    return err;
                }
            }
            open = Draw::DrawOp_End;
            break;
        }
        case Draw::DrawOp_Bezier: {
            if (!draw_has_subpath(open)) {
                return psWS.messages.lookupSingle(ErrorBlock_BadPathSequence);
            }
            if (open > Draw::DrawOp_Move) {
                draw_skipbezier(p);
                break;
            }

            MyError err = draw_bezierto(p, psWS);
            if (err) {
                return err;
            }
            break;
        }
        case Draw::DrawOp_Gap:
        case Draw::DrawOp_Line: {
            if (!draw_has_subpath(open)) {
                return psWS.messages.lookupSingle(ErrorBlock_BadPathSequence);
            }
            Draw::Point point = draw_readpoint(p);
            if (draw_should_output_subpath(open)) {
                MyError err = draw_lineto(point, psWS);
                if (err) {
                    return err;
                }
            }
            break;
        }
        default:
            return psWS.messages.lookupSingle(ErrorBlock_BadPathElement);
        }
    }
}

/* Output a path for stroking.
 * Closed strokes close open components; open strokes do not.
 * Gaps are treated as moves, which can require splitting a component
 * into multiple PostScript path components.
 */
static MyError draw_outputpathforstroke(const Draw::PathComponent* path,
                                        bool closeOpen,
                                        PDriverWS& psWS)
{
    const Draw::PathComponent* componentEnd = path;

    for (;;) {
        const Draw::PathComponent* componentStart = nullptr;
        const Draw::PathComponent* gap = nullptr;
        bool closeComponent = false;

        for (;;) {
            const Draw::PathComponent* element = componentEnd;
            Draw::DrawOp op = componentEnd->op();
            componentEnd++;

            if (op > Draw::DrawOp_Line)
                return psWS.messages.lookupSingle(ErrorBlock_BadPathElement);

            switch (op) {
            case Draw::DrawOp_End:
                if (componentStart == nullptr)
                    return nullptr;
                componentEnd = element;
                closeComponent = closeOpen;
                goto componentFound;

            case Draw::DrawOp_ContinueAt:
                componentEnd = componentEnd->continuation();
                break;

            case Draw::DrawOp_Move:
            case Draw::DrawOp_MoveInternal:
                if (componentStart != nullptr) {
                    componentEnd = element;
                    closeComponent = closeOpen;
                    goto componentFound;
                }
                componentStart = element;
                componentEnd += 2;
                gap = nullptr;
                break;

            case Draw::DrawOp_CloseWithGap:
                if (componentStart == nullptr)
                    return psWS.messages.lookupSingle(ErrorBlock_BadPathSequence);
                gap = element;
                closeComponent = false;
                goto componentFound;

            case Draw::DrawOp_CloseWithLine:
                if (componentStart == nullptr)
                    return psWS.messages.lookupSingle(ErrorBlock_BadPathSequence);
                closeComponent = true;
                goto componentFound;

            case Draw::DrawOp_Bezier:
                if (componentStart == nullptr)
                    return psWS.messages.lookupSingle(ErrorBlock_BadPathSequence);
                draw_skipbezier(componentEnd);
                break;

            case Draw::DrawOp_Gap:
                if (componentStart == nullptr)
                    return psWS.messages.lookupSingle(ErrorBlock_BadPathSequence);
                gap = element;
                draw_skippoint(componentEnd);
                break;

            case Draw::DrawOp_Line:
                if (componentStart == nullptr)
                    return psWS.messages.lookupSingle(ErrorBlock_BadPathSequence);
                draw_skippoint(componentEnd);
                break;

            default:
                return psWS.messages.lookupSingle(ErrorBlock_BadPathElement);
            }
        }

componentFound: {
            const Draw::PathComponent* p = gap ? gap : componentStart;

            for (;;) {
                Draw::DrawOp op = p->op();
                p++;

                if (op > Draw::DrawOp_Line)
                    return psWS.messages.lookupSingle(ErrorBlock_BadPathElement);

                switch (op) {
                case Draw::DrawOp_ContinueAt:
                    p = p->continuation();
                    break;

                case Draw::DrawOp_Move:
                case Draw::DrawOp_MoveInternal: {
                    Draw::Point point = draw_readpoint(p);
                    MyError err = (closeComponent && gap)
                        ? draw_lineto(point, psWS)
                        : draw_moveto(point, psWS);
                    if (err)
                        return err;
                    break;
                }

                case Draw::DrawOp_CloseWithGap:
                case Draw::DrawOp_CloseWithLine:
                    break;

                case Draw::DrawOp_Bezier: {
                    MyError err = draw_bezierto(p, psWS);
                    if (err)
                        return err;
                    break;
                }

                case Draw::DrawOp_Gap: {
                    MyError err = draw_moveto(draw_readpoint(p), psWS);
                    if (err)
                        return err;
                    break;
                }

                case Draw::DrawOp_Line: {
                    MyError err = draw_lineto(draw_readpoint(p), psWS);
                    if (err)
                        return err;
                    break;
                }

                case Draw::DrawOp_End:
                    p = componentEnd;
                    break;

                default:
                    return psWS.messages.lookupSingle(ErrorBlock_BadPathElement);
                }

                if (p == componentEnd) {
                    if (gap) {
                        p = componentStart;
                    } else {
                        if (closeComponent) {
                            MyError err = draw_closepath(psWS);
                            if (err)
                                return err;
                        }
                        break;
                    }
                }

                if (p == gap)
                    break;
            }
        }
    }
}

static MyError draw_outputpathforopenstroke(const Draw::PathComponent* path,
                                                    PDriverWS& psWS)
{
    return draw_outputpathforstroke(path, false, psWS);
}

static MyError draw_outputpathforclosedstroke(const Draw::PathComponent* path,
                                                      PDriverWS& psWS)
{
    return draw_outputpathforstroke(path, true, psWS);
}

MyError draw_boundaryonly(const Draw::PathComponent* path,
                                  const Draw::Matrix* matrix,
                                  int32_t flatness,
                                  CoreWS& ws)
{
    JobWS& job(*(JobWS*)ws.getJob());
    PDriverWS& psWS = *(PDriverWS *)&ws;
    MyError err;
    if ((err = draw_outputtransformandflatness(matrix, flatness, ws)) != nullptr)
        return err;
    if ((err = draw_outputpathforclosedstroke(path, psWS)) != nullptr)
        return err;
    if ((err = output_immstring("0 LW St ", psWS)) != nullptr)
        return err;
 
    return output_grestore(job, psWS);
}

MyError draw_interiornobdry(const Draw::PathComponent* path,
                                    uint32_t flags,
                                    const Draw::Matrix* matrix,
                                    int32_t flatness,
                                    CoreWS& ws)
{
    return draw_interior(path, flags, matrix, flatness, ws);
}

MyError draw_interior(const Draw::PathComponent* path,
                              uint32_t flags,
                              const Draw::Matrix* matrix,
                              int32_t flatness,
                              CoreWS& ws)
{
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    MyError err = draw_outputtransformandflatness(matrix, flatness,
                                                          ws);
    if (err) {
        return err;
    }
    err = draw_outputpathforfill(path, psWS);
    if (err) {
        return err;
    }
    if ((flags & 2u) != 0) {
        err = output_immstring("eo", psWS);
        if (err) {
            return err;
        }
    }
    err = output_immstring("fill ", psWS);
    if (err) {
        return err;
    }
    return output_grestore(*ps_job_ws, psWS);
}

MyError draw_interiorwithbdry(const Draw::PathComponent* path,
                                      uint32_t flags,
                                      const Draw::Matrix* matrix,
                                      int32_t flatness,
                                      CoreWS& ws)
{
    MyError err = draw_interior(path, flags, matrix, flatness, ws);
    if (err) {
        return err;
    }
    return draw_boundaryonly(path, matrix, flatness, ws);
}

static bool draw_stroke_is_easy(const Draw::CapJoin* capJoin)
{
    return capJoin->startCapStyle() <= 2 &&
           capJoin->startCapStyle() == capJoin->endCapStyle();
}

/* If both caps are the same and neither is triangular, we can output a
 * PostScript stroke directly. Otherwise, use Draw_ProcessPath to create
 * the outline and fill it.
 */
MyError draw_strokenobdry(const Draw::PathComponent* path,
                                  const Draw::Matrix* matrix,
                                  int32_t flatness,
                                  int32_t thickness,
                                  const Draw::CapJoin* capJoin,
                                  const Draw::DashPattern* dash,
                                  CoreWS& ws)
{
    return draw_stroke(path, matrix, flatness, thickness, capJoin, dash,
                       ws);
}

MyError draw_strokewithbdry(const Draw::PathComponent* path,
                                    const Draw::Matrix* matrix,
                                    int32_t flatness,
                                    int32_t thickness,
                                    const Draw::CapJoin* capJoin,
                                    const Draw::DashPattern* dash,
                                    CoreWS& ws)
{
    return draw_stroke(path, matrix, flatness, thickness, capJoin, dash,
                       ws);
}

// `draw_stroke_easy`
// This is a (comparatively) easy case - we simply need to output the path
// correctly and tell PostScript to stroke it.
static MyError draw_stroke_easy(const Draw::PathComponent* path,
                                const Draw::Matrix *matrix,
                                int32_t flatness,
                                int32_t thickness,
                                const Draw::CapJoin* capJoin,
                                const Draw::DashPattern* dash,
                                PDriverWS& psWS)
{
    MyError err;
    JobWS& job = *(JobWS*)psWS.getJob();

    if ((err = draw_outputtransformandflatness(matrix, flatness, psWS)) != nullptr)
        return err;
    if ((err = draw_outputpathforopenstroke(path, psWS)) != nullptr)
        return err;
    if ((err = draw_outputdashpattern(dash, psWS)) != nullptr)
        return err;
    if ((err = draw_outputcapandjoin(capJoin, psWS)) != nullptr)
        return err;
    if ((err = output_numberspace(thickness, psWS)) != nullptr)
        return err;
    if ((err = output_immstring("LW St ", psWS)) != nullptr)
        return err;

    return output_grestore(job, psWS);
}

MyError draw_stroke(const Draw::PathComponent* path,
                            const Draw::Matrix* matrix,
                            int32_t flatness,
                            int32_t thickness,
                            const Draw::CapJoin* capJoin,
                            const Draw::DashPattern* dashPattern,
                            CoreWS& ws)
{
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;

    if (draw_stroke_is_easy(capJoin))
        return draw_stroke_easy(path, matrix, flatness, thickness,
                                capJoin, dashPattern, psWS);

#if PSFreeFlatness
    if (flatness == 0) {
        flatness = 0x200;
    }
    flatness >>= 2;
    if (flatness < 2) {
        flatness = 2;
    }
#endif

    uint32_t size;
    MyError err = Draw::processPathSpecial(path,
                                    ProcessPath_Flatten + ProcessPath_Thicken,
                                    0, // Don't transform path
                                    flatness,
                                    thickness,
                                    capJoin,
                                    dashPattern,
                                    DrawSpec_Count,
                                    size);
    if (err) {
        return err;
    }

    // Use Draw_ProcessPath to find out how big a buffer is required for the
    // outline. Then get that size of chunk from the RMA. Then do a real
    // Draw_ProcessPath into it. (We use Draw_ProcessPath rather than
    // Draw_StrokePath to avoid the re-flattening operation after thickening,
    // as this operation simply loses accuracy and uses extra workspace...)
    ScopedPtr<char> flattened;
    if (!flattened.allocate(size))
        return MyError::OOM();

    // Put header into RMA block to make it a Draw output buffer.
    Draw::PathComponent* flattenedPath = (Draw::PathComponent*)(void*)flattened.get();
    Draw::PathComponent* header = flattenedPath;
    header[0] = Draw::DrawOp_End;
    header[1] = Draw::PathComponent::endOfPathMarker(size - 8);

    if ((err = Draw::processPath(path,
                                 ProcessPath_Flatten + ProcessPath_Thicken,
                                 nullptr,
                                 flatness,
                                 thickness,
                                 capJoin,
                                 dashPattern,
                                 flattenedPath)) != nullptr)
    {
        return err;
    }

    if ((err = draw_outputtransformandflatness(matrix, flatness, ws)) != nullptr)
        return err;

    if ((err = draw_outputbysubpaths(flattenedPath, psWS)) != nullptr)
        return err;

    return output_grestore(*ps_job_ws, psWS);
}

MyError draw_thinstroke(const Draw::PathComponent* path,
                                const Draw::Matrix* matrix,
                                int32_t flatness,
                                const Draw::DashPattern* dash,
                                CoreWS& ws)
{
    JobWS *ps_job_ws = (JobWS *)ws.currentws;
    PDriverWS& psWS = *(PDriverWS *)&ws;
    MyError err;

    if ((err = draw_outputtransformandflatness(matrix, flatness,
                                                          ws)) != nullptr)
        return err;
    if ((err = draw_outputpathforopenstroke(path, psWS)) != nullptr)
        return err;
    if ((err = draw_outputdashpattern(dash, psWS)) != nullptr)
        return err;
    if ((err = output_immstring("0 LW St ", psWS)) != nullptr)
        return err;

    return output_grestore(*ps_job_ws, psWS);
}
