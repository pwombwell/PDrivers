#ifndef CORE_DEVICE_H
#define CORE_DEVICE_H

#include "OS.h"

struct ColourTransBlock;
class CoreWS;
class CoreJobWS;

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
_kernel_oserror *configure_init(CoreWS& ws);

/* Finalise printer-specific global state (including freeing allocated RMA). */
void configure_finalise(CoreWS& ws);

/*
 * Vet PDriver_SetInfo parameters.
 *
 * regs mirrors r1-r7 from PDriver_SetInfo.
 */
_kernel_oserror *configure_vetinfo(int* regs);

/*
 * Produce backend-specific PDriver_CheckFeatures errors.
 *
 * mask     = requested feature mask.
 * value    = (requested value) AND mask.
 * features = (current features) AND mask, and differs from value.
 */
_kernel_oserror *configure_makeerror(uint32_t mask,
                                    uint32_t value,
                                    uint32_t features,
                                    CoreWS& ws);

/* Backend-specific PDriver_SetPrinter handling. */
_kernel_oserror *configure_setprinter(CoreWS& ws);

/* Raw parameters passed to PDriver_SetDriver (R1-R5). */
typedef struct CoreSetDriverArgs {
    uint32_t r1;
    uint32_t r2;
    uint32_t r3;
    uint32_t r4;
    uint32_t r5;
} CoreSetDriverArgs;

/* Backend-specific PDriver_SetDriver handling. */
_kernel_oserror *configure_setdriver(const CoreSetDriverArgs *args,
                                    CoreWS& ws);


/* Job management routines. */

/*
 * Allocate printer-specific per-job workspace.
 *
 * job_ws_out receives the job workspace pointer (CoreJobWS base).
 */
_kernel_oserror *managejob_allocate(const CoreWS& ws,
                                   CoreJobWS **job_ws_out);

/*
 * Initialise a job.
 *
 * title may be nullptr or a control/top-bit terminated title string.
 * If output is redirected to a sprite, allocate sprite/save-area here.
 */
_kernel_oserror *managejob_init(const char *title,
                               CoreJobWS *job_ws,
                               CoreWS& ws);

/*
 * Suspend a job.
 *
 * Must not produce printer output.
 */
_kernel_oserror *managejob_suspend(CoreJobWS *job_ws,
                                  CoreWS& ws);

/*
 * Resume a job.
 *
 * Must not produce printer output.
 */
void managejob_resume(CoreJobWS *job_ws,
                      CoreWS& ws);

/*
 * Finalise a job.
 *
 * If output is redirected to a sprite, restore original output destination.
 */
_kernel_oserror *managejob_finalise(CoreJobWS *job_ws,
                                   CoreWS& ws);

/*
 * Abort a job.
 *
 * Must not produce printer output.
 */
_kernel_oserror *managejob_abort(CoreJobWS *job_ws,
                                CoreWS& ws);


/* Page and box management routines. */

/*
 * Set up page state and rectangle/clip processing for the next page.
 *
 * copies        = requested copies.
 * page_sequence = sequence number or 0.
 * page_number   = optional page-number string (ASCII 33-126 text).
 */
_kernel_oserror *pagebox_setup(int32_t copies,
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
 * usersbottomleft state for the returned box (as per Device.s contract).
 */
_kernel_oserror *pagebox_nextbox(int32_t copies_in,
                                int32_t *copies_out,
                                uint32_t *rect_id_out,
                                int32_t *left_out,
                                int32_t *bottom_out,
                                int32_t *right_out,
                                int32_t *top_out,
                                CoreWS& ws);

/* Return to the maximum clip box for the current print area. */
_kernel_oserror *pagebox_setmaxbox(CoreWS& ws);

/* Fill current clip box using current usersbg/background colour. */
_kernel_oserror *pagebox_cleartobg(CoreWS& ws);

/*
 * Set a new clip box.
 *
 * Backend should clip to intersection(new box, current maximum clip box).
 */
_kernel_oserror *pagebox_setnewbox(int32_t left,
                                  int32_t bottom,
                                  int32_t right,
                                  int32_t top,
                                  CoreWS& ws);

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
_kernel_oserror *colour_setrealrgb(uint32_t bbGGRR00, CoreWS& ws);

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
_kernel_oserror *plot_linebothends(int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreWS& ws);
_kernel_oserror *plot_linestartonly(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreWS& ws);
_kernel_oserror *plot_lineendonly(int32_t x2, int32_t y2,
                                 int32_t x1, int32_t y1,
                                 int32_t x0, int32_t y0,
                                 CoreWS& ws);
_kernel_oserror *plot_linenoends(int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreWS& ws);
_kernel_oserror *plot_line(int32_t x2, int32_t y2,
                          int32_t x1, int32_t y1,
                          int32_t x0, int32_t y0,
                          CoreWS& ws);

#if defined(RealDottedLines) && RealDottedLines
_kernel_oserror *plot_dottedbothends(int32_t x2, int32_t y2,
                                    int32_t x1, int32_t y1,
                                    int32_t x0, int32_t y0,
                                    CoreWS& ws);
_kernel_oserror *plot_dottedstartonly(int32_t x2, int32_t y2,
                                     int32_t x1, int32_t y1,
                                     int32_t x0, int32_t y0,
                                     CoreWS& ws);
_kernel_oserror *plot_dottedendonly(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreWS& ws);
_kernel_oserror *plot_dottednoends(int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreWS& ws);
_kernel_oserror *plot_dotted(int32_t x2, int32_t y2,
                            int32_t x1, int32_t y1,
                            int32_t x0, int32_t y0,
                            CoreWS& ws);
#endif

_kernel_oserror *plot_point(int32_t x2, int32_t y2,
                           int32_t x1, int32_t y1,
                           int32_t x0, int32_t y0,
                           CoreWS& ws);
_kernel_oserror *plot_triangle(int32_t x2, int32_t y2,
                              int32_t x1, int32_t y1,
                              int32_t x0, int32_t y0,
                              CoreWS& ws);
_kernel_oserror *plot_rectangle(int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreWS& ws);
_kernel_oserror *plot_parallelogram(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreWS& ws);
_kernel_oserror *plot_strokecircle(int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreWS& ws);
_kernel_oserror *plot_fillcircle(int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreWS& ws);
_kernel_oserror *plot_strokearc(int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreWS& ws);
_kernel_oserror *plot_fillchord(int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreWS& ws);
_kernel_oserror *plot_fillsector(int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreWS& ws);
_kernel_oserror *plot_strokeellipse(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreWS& ws);
_kernel_oserror *plot_fillellipse(int32_t x2, int32_t y2,
                                 int32_t x1, int32_t y1,
                                 int32_t x0, int32_t y0,
                                 CoreWS& ws);

/* Fill the current clipping box. */
_kernel_oserror *plot_fillclipbox(CoreWS& ws);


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
_kernel_oserror *draw_boundaryonly(const uint8_t *path,
                                  const Draw::Matrix *matrix,
                                  int32_t flatness,
                                  CoreWS& ws);
_kernel_oserror *draw_interiornobdry(const uint8_t *path,
                                    uint32_t flags,
                                    const Draw::Matrix *matrix,
                                    int32_t flatness,
                                    CoreWS& ws);
_kernel_oserror *draw_interior(const uint8_t *path,
                              uint32_t flags,
                              const Draw::Matrix *matrix,
                              int32_t flatness,
                              CoreWS& ws);
_kernel_oserror *draw_interiorwithbdry(const uint8_t *path,
                                      uint32_t flags,
                                      const Draw::Matrix *matrix,
                                      int32_t flatness,
                                      CoreWS& ws);
_kernel_oserror *draw_strokenobdry(const uint8_t *path,
                                  const Draw::Matrix *matrix,
                                  int32_t flatness,
                                  int32_t thickness,
                                  const uint32_t *cap_join,
                                  const uint32_t *dash,
                                  CoreWS& ws);
_kernel_oserror *draw_stroke(const uint8_t *path,
                            const Draw::Matrix *matrix,
                            int32_t flatness,
                            int32_t thickness,
                            const uint32_t *cap_join,
                            const uint32_t *dash,
                            CoreWS& ws);
_kernel_oserror *draw_strokewithbdry(const uint8_t *path,
                                    const Draw::Matrix *matrix,
                                    int32_t flatness,
                                    int32_t thickness,
                                    const uint32_t *cap_join,
                                    const uint32_t *dash,
                                    CoreWS& ws);
_kernel_oserror *draw_thinstroke(const uint8_t *path,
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
 * Backend should preserve tiling behaviour of adjacent sprites as described
 * in Core/Device.s.
 */
_kernel_oserror *sprite_put(uint32_t reason,
                            const Sprite::Selector& sprite,
                           int32_t x,
                           int32_t y,
                           uint32_t gcol_action,
                           const int32_t *scale,
                           const ColourTransBlock* table,
                           int32_t handle,
                           CoreWS& ws);
_kernel_oserror *sprite_mask(uint32_t reason,
                             const Sprite::Selector& sprite,
                            int32_t x,
                            int32_t y,
                            uint32_t gcol_action,
                            const int32_t *scale,
                            const ColourTransBlock* table,
                            int32_t handle,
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
_kernel_oserror *sprite_plotmasktransformed(uint32_t reason,
                                            const Sprite::Selector& sprite,
                                           uint32_t flags,
                                           const int32_t *source_rect,
                                           uint32_t gcol_action,
                                           const int32_t *matrix_or_coords,
                                           const ColourTransBlock* table,
                                           CoreWS& ws);
_kernel_oserror *sprite_plotspritetransformed(uint32_t reason,
                                              const Sprite::Selector& sprite,
                                             uint32_t flags,
                                             const int32_t *source_rect,
                                             uint32_t gcol_action,
                                             const int32_t *matrix_or_coords,
                                             const ColourTransBlock* table,
                                             CoreWS& ws);


/* VDU 5 character handling routines. */

/*
 * Handle a VDU 5 character.
 *
 * x,y are the top-left character position in OS units, relative to lower-left
 * of user's box. (y is one screen-pixel row above the graphics cursor.)
 */
_kernel_oserror *vdu5_char(uint8_t ch,
                          int32_t x,
                          int32_t y,
                          CoreWS& ws);

/*
 * Handle VDU 5 DELETE (solid block in background colour at x,y).
 */
_kernel_oserror *vdu5_delete(int32_t x,
                            int32_t y,
                            CoreWS& ws);

/*
 * Flush buffered VDU 5 output.
 *
 * Called before likely output, before VDU controls, and before rectangle
 * boundaries are finalised.
 */
_kernel_oserror *vdu5_flush(CoreWS& ws);

/*
 * Notify that VDU 5 glyph definitions changed.
 *
 * Low-byte-only code means one character; other values may invalidate all.
 */
void vdu5_changed(CoreWS& ws, uint32_t code);


/* Font handling routines. */

/* Declare a document font; flags: bit0 fail on download failure, bit1 kerned. */
_kernel_oserror *font_declare(const char *name, uint32_t flags,
                             CoreWS& ws);

/*
 * Lose slaved font(s).
 *
 * handle == 0 means forget all tracked slave fonts for this job.
 */
_kernel_oserror *font_losefont(FontHandle handle, CoreWS& ws);

/* Soft-reset notification: all fonts were lost; clear any master/slave cache. */
void font_fontslost(CoreWS& ws);

/* Save current font colour state for multi-pass painting. */
_kernel_oserror *font_savecolours(CoreWS& ws);

/* Restore previously saved font colour state. */
_kernel_oserror *font_restorecolours(CoreWS& ws);

/*
 * Prepare for Font_Paint sequence.
 *
 * max_chars_minus1 receives chunk-size limit minus one.
 * passes receives pass count (>= 1).
 */
_kernel_oserror *font_stringstart(uint32_t *max_chars_minus1,
                                 uint32_t *passes,
                                CoreWS& ws);

/* Finish Font_Paint sequence. */
_kernel_oserror *font_stringend(CoreWS& ws);

/* Start one painting pass (countdown pass number). */
_kernel_oserror *font_passstart(uint32_t pass,
                               CoreWS& ws);

/*
 * Paint one printable chunk.
 *
 * chunk points to printable characters only; x/y are paint position in
 * millipoints relative to lower-left of user's box.
 */
_kernel_oserror *font_paintchunk(const uint8_t *chunk,
                                int32_t x,
                                int32_t y,
                                uint32_t length,
                                uint32_t pass,
                                CoreWS& ws);

/* End one painting pass (countdown pass number). */
_kernel_oserror *font_passend(uint32_t pass,
                             CoreWS& ws);

/* Set background colour using GCOL. */
_kernel_oserror *font_bg(uint32_t gcol, CoreWS& ws);

/* Set foreground colour using GCOL. */
_kernel_oserror *font_fg(uint32_t gcol, CoreWS& ws);

/* Set background colour using absolute RGB (&BBGGRR00 style). */
_kernel_oserror *font_absbg(uint32_t bbGGRR00,
                            CoreWS& ws);

/* Set foreground colour using absolute RGB (&BBGGRR00 style). */
_kernel_oserror *font_absfg(uint32_t bbGGRR00,
                            CoreWS& ws);

/*
 * Set font colour offset.
 *
 * With GCOL foreground: add offset modulo 16 to first foreground GCOL.
 * With absolute RGB foreground: offset is a hint for intermediates; sign
 * should be ignored.
 */
_kernel_oserror *font_coloffset(int32_t offset,
                                CoreWS& ws);


/* JPEG routines. */

/* Called when JPEG ctrans handle is requested. */
_kernel_oserror *jpeg_ctrans_handle(void);

/*
 * Handle intercepted JPEG_PlotScaled calls.
 *
 * jpeg points to JPEG data. x/y are plot coordinates.
 * scale points to 4 scaling factors or nullptr for unit scale.
 * length is JPEG byte size.
 */
_kernel_oserror *jpeg_plotscaled(const uint8_t *jpeg,
                                int32_t x,
                                int32_t y,
                                const int32_t *scale,
                                uint32_t length,
                                uint32_t flags,
                                CoreWS& ws);

/*
 * Handle intercepted JPEG_PlotTransformed calls.
 *
 * flags bit 0 set => matrix_or_coords points to destination coords,
 * otherwise it points to a transform matrix.
 */
_kernel_oserror *jpeg_plottransformed(const uint8_t *jpeg,
                                     uint32_t flags,
                                     const int32_t *matrix_or_coords,
                                     uint32_t length,
                                     CoreWS& ws);


/* Screen dump handling. */

/* Dump current screen output to file handle. */
_kernel_oserror *screendump_dump(int32_t handle);


/* Picture insertion. */

/*
 * Insert an illustration with destination corner coordinates.
 *
 * path points to optional Draw clipping path data (nullptr for none).
 * Destination points are bottom-left, bottom-right, top-left.
 * (Job/output handle is tracked in ws/current job state.)
 */
_kernel_oserror *picture_insert(const uint8_t *path,
                               int32_t bl_x, int32_t bl_y,
                               int32_t br_x, int32_t br_y,
                               int32_t tl_x, int32_t tl_y,
                               CoreWS& ws);


/* Device-specific MiscOp handler. */

/*
 * Decode backend-private MiscOp reasons (bit 31 set in original SWI reason).
 *
 * args mirrors mutable r1-r7 argument block for the call.
 */
_kernel_oserror *miscop_decode(uint32_t reason,
                              CoreWS& ws,
                              int* args);

#endif
