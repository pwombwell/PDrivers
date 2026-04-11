#ifndef CORE_DEVICE_H
#define CORE_DEVICE_H

#include "OS.h"

// should probably be able to forward declare these.
#include "RLib/Geometry.h"
#include "RLibX/Sprite.h"

// For _kernel_swi_regs - should probably switch to something
// better (only r1-r7 are used.)
#include "kernel.h"

struct ColourTransBlock;
class CoreWS;
class CoreJobWS;

using namespace Geometry;

/* Backend-agnostic printer device entry points (contracts from Core/Device.s). */

/*
 * The printer-independent shell handles interception policy and ESCAPE state.
 * These device hooks provide backend-specific behaviour only.
 */

/* Configuration routines. */

/*
 * Initialise printer-specific global state.
 *
 * Must initialise global PDriver_Info/PDriver_PageSize values in ws, plus
 * any backend-owned globals.
 */
MyError configure_init(CoreWS& ws);

/* Finalise printer-specific global state (including freeing allocated RMA). */
void configure_finalise(CoreWS& ws);

/*
 * Vet PDriver_SetInfo parameters.
 *
 * regs mirrors r1-r7 from PDriver_SetInfo.
 */
MyError configure_vetinfo(int* regs);

/*
 * Produce backend-specific PDriver_CheckFeatures errors.
 *
 * mask     = requested feature mask.
 * value    = (requested value) AND mask.
 * features = (current features) AND mask, and differs from value.
 */
MyError configure_makeerror(uint32_t mask,
                                    uint32_t value,
                                    uint32_t features,
                                    CoreWS& ws);

/* Backend-specific PDriver_SetPrinter handling. */
MyError configure_setprinter(CoreWS& ws);

/* Raw parameters passed to PDriver_SetDriver (R1-R5). */
typedef struct CoreSetDriverArgs {
    uint32_t r1;
    uint32_t r2;
    uint32_t r3;
    uint32_t r4;
    uint32_t r5;
} CoreSetDriverArgs;

/* Backend-specific PDriver_SetDriver handling. */
MyError configure_setdriver(const CoreSetDriverArgs *args,
                                    CoreWS& ws);


/* Job management routines. */

/*
 * Allocate printer-specific per-job workspace.
 *
 * jobWS receives the job workspace pointer (CoreJobWS base).
 */
MyError managejob_allocate(const CoreWS& ws, CoreJobWS*& jobWS);

/*
 * Destroy printer-specific per-job workspace.
 *
 * This must release jobWS using the matching backend allocation scheme.
 */
MyError managejob_destroy(CoreJobWS* jobWS);

/*
 * Initialise a job.
 *
 * title may be nullptr or a control/top-bit terminated title string.
 * If output is redirected to a sprite, allocate sprite/save-area here.
 */
MyError managejob_init(const char* title,
                               CoreJobWS& jobWS,
                               CoreWS& ws);

/*
 * Suspend a job.
 *
 * Must not produce printer output.
 */
MyError managejob_suspend(CoreJobWS *job_ws, CoreWS& ws);

/*
 * Resume a job.
 *
 * Must not produce printer output.
 */
MyError managejob_resume(CoreJobWS *job_ws, CoreWS& ws);

/*
 * Finalise a job.
 *
 * If output is redirected to a sprite, restore original output destination.
 */
MyError managejob_finalise(CoreJobWS *job_ws, CoreWS& ws);

/*
 * Abort a job.
 *
 * Must not produce printer output.
 */
MyError managejob_abort(CoreJobWS *job_ws, CoreWS& ws);


/* Page and box management routines. */

/*
 * Set up page state and rectangle/clip processing for the next page.
 *
 * copies        = requested copies.
 * page_sequence = sequence number or 0.
 * page_number   = optional page-number string (ASCII 33-126 text).
 */
MyError pagebox_setup(int32_t copies,
                              uint32_t page_sequence,
                              const char *page_number,
                              CoreWS& ws);

/*
 * Return the next box to print, or indicate end-of-page.
 *
 * copies_out == 0 means no more boxes/copies remain for this page.
 * If copies_out != 0, rect/box outputs are valid.
 *
 * On success this also prepares usersbg/usersoffset/usersbox/userstransform/
 * usersbottomleft state for the returned box.
 */
MyError pagebox_nextbox(uint32_t& copies,
                        uint32_t& rectId,
                        Geometry::Rect<OS::Unit>& box,
                        CoreWS& ws);

/* Return to the maximum clip box for the current print area. */
MyError pagebox_setmaxbox(CoreWS& ws);

/* Fill current clip box using current usersbg/background colour. */
MyError pagebox_cleartobg(CoreWS& ws);

/*
 * Set a new clip box.
 *
 * Backend should clip to intersection(new box, current maximum clip box).
 */
MyError pagebox_setnewbox(const Geometry::Rect<OS::Unit>& box, CoreWS& ws);

/*
 * Box/coordinate conventions (from Device.s):
 * - User coordinates are relative to the lower-left of the user's box.
 * - Boxes are true mathematical edges:
 *   left/bottom inclusive, right/top exclusive (in pixel terms).
 */


/* Colour handling routines. */

/*
 * Set a real RGB colour.
 *
 * bbGGRR00 is true 8-bit-per-channel colour (&BBGGRR00).
 */
MyError colour_setrealrgb(uint32_t bbGGRR00, CoreWS& ws);

/*
 * Convert RGB to closest 1-byte sprite pixel value.
 */
uint8_t colour_rgbtopixval(uint32_t bbGGRR00, CoreWS& ws);

/*
 * Convert RGB to closest wide pixel value for mode-depth-matched tables.
 *
 * value_out receives the value, bytes_out receives significant byte count
 * (1, 2 or 4).
 */
void colour_rgbtopixvalwide(uint32_t bbGGRR00,
                            uint32_t *value_out,
                            uint32_t *bytes_out,
                            CoreWS& ws);


/* Plotting routines. */

/*
 * Plot routine coordinate contract:
 * - (x2,y2) = new graphics cursor
 * - (x1,y1) = old graphics cursor
 * - (x0,y0) = older graphics cursor
 * All coordinates are relative to lower-left of user's box.
 *
 * Dotted variants use job_ws dottedpattern/dottedlength.
 */
MyError plot_linebothends(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
MyError plot_linestartonly(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
MyError plot_lineendonly(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
MyError plot_linenoends(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
MyError plot_line(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);

#if defined(RealDottedLines) && RealDottedLines
MyError plot_dottedbothends(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
MyError plot_dottedstartonly(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
MyError plot_dottedendonly(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
MyError plot_dottednoends(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
MyError plot_dotted(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
#endif

MyError plot_point(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
MyError plot_triangle(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
MyError plot_rectangle(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
MyError plot_parallelogram(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
MyError plot_strokecircle(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
MyError plot_fillcircle(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
MyError plot_strokearc(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
MyError plot_fillchord(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
MyError plot_fillsector(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
MyError plot_strokeellipse(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);
MyError plot_fillellipse(const Point<OS::Unit>& p0, // new point.
                          const Point<OS::Unit>& p1, // old point.
                          const Point<OS::Unit>& p2, // older point.
                          CoreWS& ws);

/* Fill the current clipping box. */
MyError plot_fillclipbox(CoreWS& ws);


/* Draw handling routines. */

/*
 * Draw path contract:
 * - path points to Draw path data in user coordinates.
 * - matrix may be nullptr for identity.
 * - flatness is in user coordinates.
 * - draw_interior* uses bit 1 of flags for even-odd winding rule.
 *
 * Backends must handle origin/usersoffset adjustment for path coordinates.
 */
MyError draw_boundaryonly(const uint8_t *path,
                                  const Draw::Matrix *matrix,
                                  int32_t flatness,
                                  CoreWS& ws);
MyError draw_interiornobdry(const uint8_t *path,
                                    uint32_t flags,
                                    const Draw::Matrix *matrix,
                                    int32_t flatness,
                                    CoreWS& ws);
MyError draw_interior(const uint8_t *path,
                              uint32_t flags,
                              const Draw::Matrix *matrix,
                              int32_t flatness,
                              CoreWS& ws);
MyError draw_interiorwithbdry(const uint8_t *path,
                                      uint32_t flags,
                                      const Draw::Matrix *matrix,
                                      int32_t flatness,
                                      CoreWS& ws);
MyError draw_strokenobdry(const uint8_t *path,
                                  const Draw::Matrix *matrix,
                                  int32_t flatness,
                                  int32_t thickness,
                                  const uint32_t *cap_join,
                                  const uint32_t *dash,
                                  CoreWS& ws);
MyError draw_stroke(const uint8_t *path,
                            const Draw::Matrix *matrix,
                            int32_t flatness,
                            int32_t thickness,
                            const uint32_t *cap_join,
                            const uint32_t *dash,
                            CoreWS& ws);
MyError draw_strokewithbdry(const uint8_t *path,
                                    const Draw::Matrix *matrix,
                                    int32_t flatness,
                                    int32_t thickness,
                                    const uint32_t *cap_join,
                                    const uint32_t *dash,
                                    CoreWS& ws);
MyError draw_thinstroke(const uint8_t *path,
                                const Draw::Matrix *matrix,
                                int32_t flatness,
                                const uint32_t *dash,
                                CoreWS& ws);


/* Sprite handling routines. */

/*
 * sprite_put/sprite_mask contract:
 * - reason selects selector interpretation (system/user area, name/pointer).
 * - x,y are OS units relative to lower-left of current rectangle.
 * - gcol_action uses SpriteOp semantics; core passes only relevant bits:
 *   bit 3 = use mask, bit 4 = prefer sprite palette over translation table.
 * - scale points to x-mag,y-mag,x-div,y-div or nullptr for no scaling.
 * - table points to translation table or nullptr for none.
 *
 * Backend should preserspve tiling behaviour of adjacent sprites as described
 * in Core/Device.s.
 */
MyError sprite_put(uint32_t reason,
                   const Sprite::Selector& sprite,
                   const Point<OS::Unit>& point,
                   OS::GCOLAction gcolAction,
                   const Sprite::ScaleFactor* scale,
                   const ColourTrans::Block* table,
                   CoreWS& ws);
MyError sprite_mask(uint32_t reason,
                   const Sprite::Selector& sprite,
                   const Point<OS::Unit>& point,
                   const Sprite::ScaleFactor* scale,
                   CoreWS& ws);

/* Transformed sprite handling routines. */

/*
 * Transformed sprite contract:
 * - flags bit 0 set: matrix_or_coords points to destination coordinates;
 *   clear: matrix_or_coords points to Draw-style matrix.
 * - flags bit 1 set: source_rect points to {lowx,lowy,highx,highy}
 *   (low inclusive, high exclusive).
 * - table points to translation table or nullptr for none.
 *
 * Destination-coordinates mode maps source corners as:
 *   x0,y1 -> X0,Y0
 *   x1,y1 -> X1,Y1
 *   x1,y0 -> X2,Y2
 *   x0,y0 -> X3,Y3
 */
MyError sprite_plotspritetransformed(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     uint32_t flags,
                                     const Rect<OS::Unit>* sourceRect,
                                     uint32_t gcolAction,
                                     const Draw::Matrix& matrix,
                                     const ColourTrans::Block* table,
                                     CoreWS& ws);
MyError sprite_plotspritetransformed(uint32_t reason,
                                     const Sprite::Selector& sprite,
                                     uint32_t flags,
                                     const Rect<OS::Unit>* sourceRect,
                                     uint32_t gcolAction,
                                     const Sprite::Coords& coords,
                                     const ColourTrans::Block* table,
                                     CoreWS& ws);

MyError sprite_plotmasktransformed(uint32_t reason,
                                   const Sprite::Selector& sprite,
                                   uint32_t flags,
                                   const Rect<OS::Unit>* sourceRect,
                                   uint32_t gcolAction,
                                   const Draw::Matrix& matrix,
                                   CoreWS& ws);
MyError sprite_plotmasktransformed(uint32_t reason,
                                   const Sprite::Selector& sprite,
                                   uint32_t flags,
                                   const Rect<OS::Unit>* sourceRect,
                                   uint32_t gcolAction,
                                   const Sprite::Coords& coords,
                                   CoreWS& ws);

/* VDU 5 character handling routines. */

/*
 * Handle a VDU 5 character.
 *
 * x,y are the top-left character position in OS units, relative to lower-left
 * of user's box. (y is one screen-pixel row above the graphics cursor.)
 */
MyError vdu5_char(uint8_t ch,
                          int32_t x,
                          int32_t y,
                          CoreWS& ws);

/*
 * Handle VDU 5 DELETE (solid block in background colour at x,y).
 */
MyError vdu5_delete(int32_t x,
                            int32_t y,
                            CoreWS& ws);

/*
 * Flush buffered VDU 5 output.
 *
 * Called before likely output, before VDU controls, and before rectangle
 * boundaries are finalised.
 */
MyError vdu5_flush(CoreWS& ws);

/*
 * Notify that VDU 5 glyph definitions changed.
 *
 * Low-byte-only code means one character; other values may invalidate all.
 */
void vdu5_changed(CoreWS& ws, uint32_t code);


/* Font handling routines. */

/* Set background colour using GCOL. */
MyError font_bg(uint32_t gcol, CoreWS& ws);

/* Set foreground colour using GCOL. */
MyError font_fg(uint32_t gcol, CoreWS& ws);

/* Set background colour using absolute RGB (&BBGGRR00 style). */
MyError font_absbg(uint32_t bbGGRR00, CoreWS& ws);

/* Set foreground colour using absolute RGB (&BBGGRR00 style). */
MyError font_absfg(uint32_t bbGGRR00, CoreWS& ws);

/*
 * Set font colour offset.
 *
 * With GCOL foreground: add offset modulo 16 to first foreground GCOL.
 * With absolute RGB foreground: offset is a hint for intermediates; sign
 * should be ignored.
 */
MyError font_coloffset(int32_t offset, CoreWS& ws);

/* Save current font colour state for multi-pass painting. */
MyError font_savecolours(CoreWS& ws);

/*
 * Prepare for Font_Paint sequence.
 *
 * max_chars_minus1 receives chunk-size limit minus one.
 * passes receives pass count (>= 1).
 */
MyError font_stringstart(uint32_t *max_chars_minus1,
                                 uint32_t *passes,
                                CoreWS& ws);


/* Start one painting pass (countdown pass number). */
MyError font_passstart(uint32_t pass,
                               CoreWS& ws);

/*
 * Paint one printable chunk.
 *
 * chunk points to printable characters only; position is the paint position in
 * millipoints relative to lower-left of user's box.
 */
MyError font_paintchunk(const uint8_t *chunk,
                                const Geometry::Point<OS::Millipoint>& position,
                                uint32_t length,
                                uint32_t pass,
                                CoreWS& ws);

/* End one painting pass (countdown pass number). */
MyError font_passend(uint32_t pass, CoreWS& ws);

/* Finish Font_Paint sequence. */
MyError font_stringend(CoreWS& ws);

/* Lose slaved font(s).
 *
 * handle == 0 means forget all tracked slave fonts for this job.
 */
MyError font_losefont(FontHandle handle, CoreWS& ws);

/* Soft-reset notification: all fonts were lost; clear any master/slave cache. */
void font_fontslost(CoreWS& ws);

/* Declare a document font; flags: bit0 fail on download failure, bit1 kerned. */
MyError font_declare(const char *name, uint32_t flags,
                             CoreWS& ws);


/* JPEG routines. */

/* Called when JPEG ctrans handle is requested. */
MyError jpeg_ctrans_handle(void* outTableDescriptor,
                                   CoreWS& ws);

/*
 * Handle intercepted JPEG_PlotScaled calls.
 *
 *   R0 = pointer to JPEG loaded in memory
 *   R1 = x coordinate for plot
 *   R2 = y coordinate for plot
 *   R3 = pointer to scale factors or 0
 *   R4 = length of data in memory (bytes)
 *   R5 = Flags (ignored by this routine)
 *         b0 set: dither output when plotting 24 bit JPEG at 8bpp or below
 */
MyError jpeg_plotscaled(const uint8_t* jpeg, uint32_t len,
                        uint32_t flags,
                        OS::Unit x, OS::Unit y,
                        const Sprite::ScaleFactor* scale,
                        CoreWS& ws);

/*
 * Handle intercepted JPEG_PlotTransformed calls.
 *
 * flags bit 0 set => matrix_or_coords points to destination coords,
 * otherwise it points to a transform matrix.
 */
MyError jpeg_plottransformed(const uint8_t *jpeg, uint32_t length,
                             const Draw::Matrix& matrix, CoreWS& ws);

MyError jpeg_plottransformed(const uint8_t *jpeg, uint32_t length,
                             const Sprite::Coords& coords, CoreWS& ws);

/* Screen dump handling. */

/* Dump current screen output to file handle. */
MyError screendump_dump(int32_t handle);


/* Picture insertion. */

/*
 * Insert an illustration with destination corner coordinates.
 *
 * handle is the file handle for the illustration source.
 * path points to optional Draw clipping path data (nullptr for none).
 * Destination points are bottom-left, bottom-right, top-left.
 */
MyError picture_insert(int32_t handle,
                       const uint8_t* path,
                       int32_t bl_x, int32_t bl_y,
                       int32_t br_x, int32_t br_y,
                       int32_t tl_x, int32_t tl_y,
                       CoreWS& ws);

inline MyError picture_insert(const uint8_t* path,
                              int32_t bl_x, int32_t bl_y,
                              int32_t br_x, int32_t br_y,
                              int32_t tl_x, int32_t tl_y,
                              CoreWS& ws)
{
    return picture_insert(0, path,
                          bl_x, bl_y,
                          br_x, br_y,
                          tl_x, tl_y,
                          ws);
}


/* Device-specific MiscOp handler. */

/*
 * Decode backend-private MiscOp reasons (bit 31 set in original SWI reason).
 *
 */
MyError miscop_decode(uint32_t reason, _kernel_swi_regs* args, CoreWS& ws);

#endif
