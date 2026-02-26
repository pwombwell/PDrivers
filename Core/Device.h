#ifndef CORE_DEVICE_H
#define CORE_DEVICE_H

#include <stdint.h>

#include "kernel.h"
#include "Core/Workspace.h"
#include "Core/Vdu5.h"

/* Backend-agnostic printer device entry points (see Core/Device.s). */

/* Configuration routines. */
/* configure_init:
 * Driver-specific configuration init. Must populate info_globalvalues and
 * size_globalvalues (and any driver-owned globals).
 */
_kernel_oserror *configure_init(CoreGlobalWorkspace *core_ws);
/* configure_finalise: driver-specific configuration shutdown. */
void configure_finalise(CoreGlobalWorkspace *core_ws);

/* configure_vetinfo: vet parameters passed to PDriver_SetInfo (r1..r7). */
_kernel_oserror *configure_vetinfo(_kernel_swi_regs* regs);

/* configure_makeerror:
 * Produce an error for PDriver_CheckFeatures (mask/value/features).
 * core_ws is the module workspace pointer (R12 in the assembler code).
 */
_kernel_oserror *configure_makeerror(uint32_t mask,
                                    uint32_t value,
                                    uint32_t features,
                                    CoreGlobalWorkspace *core_ws);
/* configure_setprinter: handle PDriver_SetPrinter for this backend. */
_kernel_oserror *configure_setprinter(CoreGlobalWorkspace *core_ws);
/* Raw parameters passed to PDriver_SetDriver (R1-R5). */
typedef struct CoreSetDriverArgs {
    uint32_t r1;
    uint32_t r2;
    uint32_t r3;
    uint32_t r4;
    uint32_t r5;
} CoreSetDriverArgs;

/* configure_setdriver:
 * Handle PDriver_SetDriver for this backend.
 * For PostScript, r1 is interpreted as:
 *   bit 0 set => append CTRL-D at end of output.
 *   bit 1 set => verbose prologue required.
 *   bit 2 set => auto-accent generation required.
 *   bit 3-7 define target level (bit 3 set => Level 2).
 */
_kernel_oserror *configure_setdriver(const CoreSetDriverArgs *args,
                                    CoreGlobalWorkspace *core_ws);

/* Job management routines. */
/* managejob_allocate:
 * Allocate job workspace for a print job.
 * handle is the job file handle.
 * job_ws_out returns the base of the job workspace (error buffer start).
 */
_kernel_oserror *managejob_allocate(const CoreGlobalWorkspace *core_ws,
                                   CoreJobWorkspace **job_ws_out);
/* managejob_init:
 * Initialise a job. title may be NULL, handle is job file handle.
 */
_kernel_oserror *managejob_init(const char *title,
                               CoreJobWorkspace *job_ws,
                               CoreGlobalWorkspace *core_ws);
/* managejob_finalise: finalise a job before closing. */
_kernel_oserror *managejob_finalise(CoreJobWorkspace *job_ws,
                                   CoreGlobalWorkspace *core_ws);
/* managejob_suspend: suspend a job (no output should be produced). */
_kernel_oserror *managejob_suspend(CoreJobWorkspace *job_ws,
                                  CoreGlobalWorkspace *core_ws);
/* managejob_resume: resume a suspended job (no output should be produced). */
void managejob_resume(CoreJobWorkspace *job_ws,
                      CoreGlobalWorkspace *core_ws);
/* managejob_abort: abort a job (no output should be produced). */
_kernel_oserror *managejob_abort(CoreJobWorkspace *job_ws,
                                CoreGlobalWorkspace *core_ws);

/* Page and box management routines. */
/* pagebox_setup:
 * Establish page layout and initial clip box list for the job.
 */
_kernel_oserror *pagebox_setup(int32_t copies,
                              uint32_t page_sequence,
                              const char *page_number,
                              CoreGlobalWorkspace *core_ws);
/* pagebox_nextbox:
 * Return the next clip box to print. Copies/rect outputs are filled in.
 */
_kernel_oserror *pagebox_nextbox(int32_t copies_in,
                                int32_t *copies_out,
                                uint32_t *rect_id_out,
                                int32_t *left_out,
                                int32_t *bottom_out,
                                int32_t *right_out,
                                int32_t *top_out,
                                CoreGlobalWorkspace *core_ws);
/* pagebox_setmaxbox: reset clipping to the maximum page box. */
_kernel_oserror *pagebox_setmaxbox(CoreGlobalWorkspace *core_ws);
/* pagebox_cleartobg: clear the current clip box to background. */
_kernel_oserror *pagebox_cleartobg(CoreGlobalWorkspace *core_ws);
/* pagebox_setnewbox: set a new clip box (left/bottom/right/top). */
_kernel_oserror *pagebox_setnewbox(int32_t left,
                                  int32_t bottom,
                                  int32_t right,
                                  int32_t top,
                                  CoreGlobalWorkspace *core_ws);

/* Colour handling routines. */
/* colour_setrealrgb: set output colour using &BBGGRR00. */
_kernel_oserror *colour_setrealrgb(uint32_t bbGGRR00, CoreGlobalWorkspace *core_ws);
/* colour_rgbtopixval: map RGB to sprite translation pixel value. */
uint8_t colour_rgbtopixval(uint32_t bbGGRR00, CoreGlobalWorkspace *core_ws);
/* colour_rgbtopixvalwide: map RGB to pixel value and return byte size. */
void colour_rgbtopixvalwide(uint32_t bbGGRR00,
                            uint32_t *value_out,
                            uint32_t *bytes_out,
                            CoreGlobalWorkspace *core_ws);

/* Plotting routines. */
_kernel_oserror *plot_linebothends(int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_linestartonly(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_lineendonly(int32_t x2, int32_t y2,
                                 int32_t x1, int32_t y1,
                                 int32_t x0, int32_t y0,
                                 CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_linenoends(int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_line(int32_t x2, int32_t y2,
                          int32_t x1, int32_t y1,
                          int32_t x0, int32_t y0,
                          CoreGlobalWorkspace *core_ws);

#if defined(RealDottedLines) && RealDottedLines
_kernel_oserror *plot_dottedbothends(int32_t x2, int32_t y2,
                                    int32_t x1, int32_t y1,
                                    int32_t x0, int32_t y0,
                                    CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_dottedstartonly(int32_t x2, int32_t y2,
                                     int32_t x1, int32_t y1,
                                     int32_t x0, int32_t y0,
                                     CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_dottedendonly(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_dottednoends(int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_dotted(int32_t x2, int32_t y2,
                            int32_t x1, int32_t y1,
                            int32_t x0, int32_t y0,
                            CoreGlobalWorkspace *core_ws);
#endif

_kernel_oserror *plot_point(int32_t x2, int32_t y2,
                           int32_t x1, int32_t y1,
                           int32_t x0, int32_t y0,
                           CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_triangle(int32_t x2, int32_t y2,
                              int32_t x1, int32_t y1,
                              int32_t x0, int32_t y0,
                              CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_rectangle(int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_parallelogram(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_strokecircle(int32_t x2, int32_t y2,
                                  int32_t x1, int32_t y1,
                                  int32_t x0, int32_t y0,
                                  CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_fillcircle(int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_strokearc(int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_fillchord(int32_t x2, int32_t y2,
                               int32_t x1, int32_t y1,
                               int32_t x0, int32_t y0,
                               CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_fillsector(int32_t x2, int32_t y2,
                                int32_t x1, int32_t y1,
                                int32_t x0, int32_t y0,
                                CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_strokeellipse(int32_t x2, int32_t y2,
                                   int32_t x1, int32_t y1,
                                   int32_t x0, int32_t y0,
                                   CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_fillellipse(int32_t x2, int32_t y2,
                                 int32_t x1, int32_t y1,
                                 int32_t x0, int32_t y0,
                                 CoreGlobalWorkspace *core_ws);
_kernel_oserror *plot_fillclipbox(CoreGlobalWorkspace *core_ws);

/* Draw handling routines. */
_kernel_oserror *draw_boundaryonly(const uint8_t *path,
                                  const int32_t *matrix,
                                  int32_t flatness,
                                  CoreGlobalWorkspace *core_ws);
_kernel_oserror *draw_interiornobdry(const uint8_t *path,
                                    uint32_t flags,
                                    const int32_t *matrix,
                                    int32_t flatness,
                                    CoreGlobalWorkspace *core_ws);
_kernel_oserror *draw_interior(const uint8_t *path,
                              uint32_t flags,
                              const int32_t *matrix,
                              int32_t flatness,
                              CoreGlobalWorkspace *core_ws);
_kernel_oserror *draw_interiorwithbdry(const uint8_t *path,
                                      uint32_t flags,
                                      const int32_t *matrix,
                                      int32_t flatness,
                                      CoreGlobalWorkspace *core_ws);
_kernel_oserror *draw_strokenobdry(const uint8_t *path,
                                  const int32_t *matrix,
                                  int32_t flatness,
                                  int32_t thickness,
                                  const uint32_t *cap_join,
                                  const uint32_t *dash,
                                  CoreGlobalWorkspace *core_ws);
_kernel_oserror *draw_stroke(const uint8_t *path,
                            const int32_t *matrix,
                            int32_t flatness,
                            int32_t thickness,
                            const uint32_t *cap_join,
                            const uint32_t *dash,
                            CoreGlobalWorkspace *core_ws);
_kernel_oserror *draw_strokewithbdry(const uint8_t *path,
                                    const int32_t *matrix,
                                    int32_t flatness,
                                    int32_t thickness,
                                    const uint32_t *cap_join,
                                    const uint32_t *dash,
                                    CoreGlobalWorkspace *core_ws);
_kernel_oserror *draw_thinstroke(const uint8_t *path,
                                const int32_t *matrix,
                                int32_t flatness,
                                const uint32_t *dash,
                                CoreGlobalWorkspace *core_ws);

/* Sprite handling routines. */
_kernel_oserror *sprite_put(OS_SpriteOp::Flags spriteFlags,
                            OS_SpriteOp::Area* spriteArea,
                            OS_SpriteOp::Id spriteId,
                           int32_t x,
                           int32_t y,
                           uint32_t gcol_action,
                           const int32_t *scale,
                           const void *trans_table,
                           int32_t handle,
                           CoreGlobalWorkspace *core_ws);
_kernel_oserror *sprite_mask(uint32_t reason,
                            const void *sprite_area,
                            const void *sprite_name_or_ptr,
                            int32_t x,
                            int32_t y,
                            uint32_t gcol_action,
                            const int32_t *scale,
                            const void *trans_table,
                            int32_t handle,
                            CoreGlobalWorkspace *core_ws);

/* Transformed sprite handling routines. */
_kernel_oserror *sprite_plotmasktransformed(uint32_t reason,
                                           const void *sprite_area,
                                           const void *sprite_name_or_ptr,
                                           uint32_t flags,
                                           const int32_t *source_rect,
                                           uint32_t gcol_action,
                                           const int32_t *matrix_or_coords,
                                           const void *trans_table,
                                           int32_t handle,
                                           CoreGlobalWorkspace *core_ws);
_kernel_oserror *sprite_plotspritetransformed(uint32_t reason,
                                             const void *sprite_area,
                                             const void *sprite_name_or_ptr,
                                             uint32_t flags,
                                             const int32_t *source_rect,
                                             uint32_t gcol_action,
                                             const int32_t *matrix_or_coords,
                                             const void *trans_table,
                                             int32_t handle,
                                             CoreGlobalWorkspace *core_ws);

/* VDU 5 character handling routines. */
_kernel_oserror *vdu5_char(uint8_t ch,
                          int32_t x,
                          int32_t y,
                          CoreGlobalWorkspace *core_ws);
_kernel_oserror *vdu5_delete(int32_t x,
                            int32_t y,
                            CoreGlobalWorkspace *core_ws);
_kernel_oserror *vdu5_flush(CoreGlobalWorkspace *core_ws);
/* Notify that VDU 5 character definitions have changed.
 * If code has bits outside the low byte, all definitions are invalidated.
 */
void vdu5_changed(CoreGlobalWorkspace *core_ws, uint32_t code);

/* Font handling routines. */
_kernel_oserror *font_declare(const char *name, uint32_t flags,
                             CoreGlobalWorkspace *core_ws);
_kernel_oserror *font_losefont(FontHandle handle, CoreGlobalWorkspace *core_ws);
void font_fontslost(CoreGlobalWorkspace *core_ws);
_kernel_oserror *font_savecolours(CoreGlobalWorkspace *core_ws);
_kernel_oserror *font_restorecolours(CoreGlobalWorkspace *core_ws);
_kernel_oserror *font_stringstart(uint32_t *max_chars_minus1,
                                 uint32_t *passes,
                                CoreGlobalWorkspace *core_ws);
_kernel_oserror *font_stringend(CoreGlobalWorkspace *core_ws);
_kernel_oserror *font_passstart(uint32_t pass,
                               CoreGlobalWorkspace *core_ws);
_kernel_oserror *font_passend(uint32_t pass,
                             CoreGlobalWorkspace *core_ws);
_kernel_oserror *font_paintchunk(const uint8_t *chunk,
                                int32_t x,
                                int32_t y,
                                uint32_t length,
                                uint32_t pass,
                                CoreGlobalWorkspace *core_ws);
_kernel_oserror *font_bg(uint32_t gcol, CoreGlobalWorkspace *core_ws);
_kernel_oserror *font_fg(uint32_t gcol, CoreGlobalWorkspace *core_ws);
_kernel_oserror *font_absbg(uint32_t bbGGRR00,
                            CoreGlobalWorkspace *core_ws);
_kernel_oserror *font_absfg(uint32_t bbGGRR00,
                            CoreGlobalWorkspace *core_ws);
_kernel_oserror *font_coloffset(int32_t offset,
                                CoreGlobalWorkspace *core_ws);

/* JPEG routines. */
/* jpeg_ctrans_handle: called if a JPEG ctrans handle is requested (usually unused). */
_kernel_oserror *jpeg_ctrans_handle(void);
/* Handle intercepted JPEG_PlotScaled calls.
 *   jpeg points to JPEG data in memory.
 *   x, y are plot coordinates.
 *   scale points to 4 scaling factors, or NULL for unit scale.
 *   length is the size of the JPEG data in bytes.
 *   flags bit 0 set => dither 24bpp JPEGs at 8bpp or below (ignored).
 */
_kernel_oserror *jpeg_plotscaled(const uint8_t *jpeg,
                                int32_t x,
                                int32_t y,
                                const int32_t *scale,
                                uint32_t length,
                                uint32_t flags,
                                CoreGlobalWorkspace *core_ws);
/* Handle intercepted JPEG_PlotTransformed calls.
 *   jpeg points to JPEG data in memory.
 *   flags bit 0 set => matrix_or_coords points to destination coordinates,
 *                      else it points to a transform matrix.
 *   matrix_or_coords points to a Draw-style matrix or destination block.
 *   length is the size of the JPEG data in bytes.
 */
_kernel_oserror *jpeg_plottransformed(const uint8_t *jpeg,
                                     uint32_t flags,
                                     const int32_t *matrix_or_coords,
                                     uint32_t length,
                                     CoreGlobalWorkspace *core_ws);

/* Screen dump handling. */
_kernel_oserror *screendump_dump(int32_t handle);

/* Picture insertion. */
_kernel_oserror *picture_insert(const uint8_t *path,
                               int32_t bl_x, int32_t bl_y,
                               int32_t br_x, int32_t br_y,
                               int32_t tl_x, int32_t tl_y,
                               CoreGlobalWorkspace *core_ws);

/* Device-specific MiscOp handler for the backend.
 * core_ws is the module workspace pointer (R12 in the assembler code).
 * args mirrors registers r1-r7 for the MiscOp call and can be updated.
 */
_kernel_oserror *miscop_decode(uint32_t reason,
                              CoreGlobalWorkspace *core_ws,
                              _kernel_swi_regs *args);

#endif
