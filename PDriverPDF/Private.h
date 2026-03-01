#ifndef PDRIVERPDF_PRIVATE_H
#define PDRIVERPDF_PRIVATE_H

#include <stdint.h>

#include "kernel.h"
#include "PDriverPDF/GlobalWS.h"
#include "PDriverPDF/JobWS.h"

/* Private subroutines only needed for the PDF printer driver. */

/* Output a string of printable characters as a PostScript string, taking care:
 *   (a) not to produce lines of more than 72 characters.
 *   (b) to output characters outside the range ASCII 32-126 as octal escape
 *       sequences.
 *   (c) to output "(", ")" and "\\" as escape sequences.
 * Entry: str points to first character.
 *        len is number of characters.
 *        handle is the job's file handle.
 *        String is guaranteed not to contain control characters (but may
 *          include DELETEs, which will be output as octal escape sequences).
 */
_kernel_oserror *output_PSstring(const uint8_t *str, uint32_t len,
                                 PDriverPDFGlobalWorkspace *pw);
_kernel_oserror *output_PSstringBackwards(const uint8_t *str, uint32_t len,
                                          PDriverPDFGlobalWorkspace *pw);

/* Ensure that we are using the OS co-ordinate system. */
_kernel_oserror *ensure_OScoords(PDriverPDFJobWorkspace *ps_job_ws,
                                 PDriverPDFGlobalWorkspace *ps_ws);

/* Ensure that we are using the text co-ordinate system with the correct
 * current font factors.
 */
_kernel_oserror *ensure_textcoords(PDriverPDFJobWorkspace *ps_job_ws,
                                   PDriverPDFGlobalWorkspace *ps_ws);

/* Output save/restore and update the colour control information accordingly. */
_kernel_oserror *output_save(PDriverPDFJobWorkspace *ps_job_ws,
                             PDriverPDFGlobalWorkspace *ps_ws);
_kernel_oserror *output_gsave(PDriverPDFJobWorkspace *ps_job_ws,
                              PDriverPDFGlobalWorkspace *ps_ws);
_kernel_oserror *output_restore(PDriverPDFJobWorkspace *ps_job_ws,
                                PDriverPDFGlobalWorkspace *ps_ws);
_kernel_oserror *output_grestore(PDriverPDFJobWorkspace *ps_job_ws,
                                 PDriverPDFGlobalWorkspace *ps_ws);

/* Send the single character to the file handle. */
_kernel_oserror *output_character(uint8_t ch, PDriverPDFGlobalWorkspace *pw);

/* Send an immediate string (terminated by ASCII 0). */
_kernel_oserror *output_immstring(const char *s, PDriverPDFGlobalWorkspace *pw);

/* Send the string pointed to by s and terminated by any character not
 * between min and max (inclusive).
 */
_kernel_oserror *output_string(const char *s, uint8_t min, uint8_t max,
                               PDriverPDFGlobalWorkspace *pw);

/* Send the string pointed to by s and containing len characters, but only
 * outputting characters between min and max (inclusive).
 */
_kernel_oserror *output_stringN(const char *s, int32_t len, uint8_t min, uint8_t max,
                                PDriverPDFGlobalWorkspace *pw);

/* Put an immediate string through OS_GSTrans and send the results. */
_kernel_oserror *output_immgstring(const char *s, PDriverPDFGlobalWorkspace *pw);

/* Put the string pointed to by s through OS_GSTrans and send the results. */
_kernel_oserror *output_gstring(const char *s, PDriverPDFGlobalWorkspace *pw);

/* Output a byte as a two digit hexadecimal number. */
_kernel_oserror *output_hexbyte(uint8_t value, PDriverPDFGlobalWorkspace *pw);

/* Output an integer in decimal format. */
_kernel_oserror *output_number(int32_t value, PDriverPDFGlobalWorkspace *pw);

/* Output an integer in decimal format, followed by a space. */
_kernel_oserror *output_numberspace(int32_t value, PDriverPDFGlobalWorkspace *pw);

/* Output a fixed-point value as a decimal real (numerator/denominator). */
_kernel_oserror *output_real(int32_t numerator,
                             int32_t denominator,
                             PDriverPDFGlobalWorkspace *ps_ws);

/* Output a byte buffer verbatim (binary-safe). */
_kernel_oserror *output_bytes(const uint8_t *data,
                              uint32_t length,
                              PDriverPDFGlobalWorkspace *ps_ws);

/* Output a coordinate pair (x, y) in decimal format. */
_kernel_oserror *output_coordpair(int32_t x, int32_t y, PDriverPDFGlobalWorkspace *pw);

/* Output the RGB value in the top 24 bits of bbGGRR00 in decimal format. */
_kernel_oserror *output_rgbvalue(uint32_t bbGGRR00, PDriverPDFGlobalWorkspace *pw);

/* Read the value of a system variable and print it to the output stream. */
_kernel_oserror *output_variable(const char *name, PDriverPDFGlobalWorkspace *pw);

/* Buffered byte output. */
_kernel_oserror *bput(char ch, PDriverPDFGlobalWorkspace *pw);
_kernel_oserror *bput_flush(PDriverPDFGlobalWorkspace *pw);

/* ---- PDF writer helpers ---- */
_kernel_oserror *pdf_begin_document(PDriverPDFJobWorkspace *pdf_job_ws,
                                    PDriverPDFGlobalWorkspace *pdf_ws,
                                    const char *title);
_kernel_oserror *pdf_end_document(PDriverPDFJobWorkspace *pdf_job_ws,
                                 PDriverPDFGlobalWorkspace *pdf_ws);
_kernel_oserror *pdf_begin_page(int32_t left,
                               int32_t bottom,
                               int32_t right,
                               int32_t top,
                            PDriverPDFJobWorkspace *pdf_job_ws,
                               PDriverPDFGlobalWorkspace *pdf_ws);
_kernel_oserror *pdf_end_page(PDriverPDFJobWorkspace *pdf_job_ws,
                             PDriverPDFGlobalWorkspace *pdf_ws);
_kernel_oserror *pdf_register_image(const uint8_t *jpeg,
                                   uint32_t length,
                                   uint32_t width,
                                   uint32_t height,
                                   uint32_t color_flags,
                                   uint32_t *xobj_name_out,
                                PDriverPDFJobWorkspace *pdf_job_ws,
                                   PDriverPDFGlobalWorkspace *pdf_ws);
_kernel_oserror *pdf_register_font(const char *font_name,
                                  uint32_t flags,
                                  uint32_t *resource_id_out,
                                PDriverPDFJobWorkspace *pdf_job_ws,
                                  PDriverPDFGlobalWorkspace *pdf_ws);

/* Arithmetic helpers used by PageBox. */
void arith_dpmult(int32_t a, int32_t b, int32_t *lo, int32_t *hi);
void arith_dpdivmod(int32_t dividend_lo, int32_t dividend_hi, uint32_t divisor,
                    int32_t *quotient, uint32_t *remainder);

#if Medusa
/* Massage a sprite mode word into an 8bpp greyscale mode of same DPI. */
OS_SpriteOp::ModeWord medusa_same_dpi_g256_mode(OS_SpriteOp::ModeWord modeWord);
#endif

/* PostScript Level 2 ASCII85 encoding. */
_kernel_oserror *ascii85_begin(PDriverPDFGlobalWorkspace *pw);
_kernel_oserror *ascii85_block(const uint8_t *data, uint32_t length,
                               PDriverPDFGlobalWorkspace *pw);
_kernel_oserror *ascii85_byte(uint8_t value, PDriverPDFGlobalWorkspace *pw);
_kernel_oserror *ascii85_end(PDriverPDFGlobalWorkspace *pw);

#endif
