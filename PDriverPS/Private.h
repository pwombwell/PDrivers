#ifndef PDRIVERPS_PRIVATE_H
#define PDRIVERPS_PRIVATE_H

#include <stdint.h>

#include "kernel.h"
#include "PDriverPS/GlobalWS.h"
#include "PDriverPS/JobWS.h"

/* Private subroutines only needed for the PostScript printer driver. */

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
_kernel_oserror *output_PSstring(const uint8_t *str,
                                uint32_t len,
                            PDriverPSGlobalWorkspace *ps_ws);
_kernel_oserror *output_PSstringBackwards(const uint8_t *str,
                                         uint32_t len,
                                        PDriverPSGlobalWorkspace *ps_ws);

/* Ensure that we are using the OS co-ordinate system. */
_kernel_oserror *ensure_OScoords(PDriverPSJobWorkspace *ps_job_ws,
                                 PDriverPSGlobalWorkspace *ps_ws);

/* Ensure that we are using the text co-ordinate system with the correct
 * current font factors.
 */
_kernel_oserror *ensure_textcoords(PDriverPSJobWorkspace *ps_job_ws,
                                   PDriverPSGlobalWorkspace *ps_ws);

/* Output save/restore and update the colour control information accordingly. */
_kernel_oserror *output_save(PDriverPSJobWorkspace *ps_job_ws,
                             PDriverPSGlobalWorkspace *ps_ws);
_kernel_oserror *output_gsave(PDriverPSJobWorkspace *ps_job_ws,
                              PDriverPSGlobalWorkspace *ps_ws);
_kernel_oserror *output_restore(PDriverPSJobWorkspace *ps_job_ws,
                                PDriverPSGlobalWorkspace *ps_ws);
_kernel_oserror *output_grestore(PDriverPSJobWorkspace *ps_job_ws,
                                 PDriverPSGlobalWorkspace *ps_ws);

/* Send the single character to the file handle. */
_kernel_oserror *output_character(char c, PDriverPSGlobalWorkspace *pw);

/* Send an immediate string (terminated by ASCII 0). */
_kernel_oserror *output_immstring(const char *s, PDriverPSGlobalWorkspace *pw);

/* Send the string pointed to by s and terminated by any character not
 * between min and max (inclusive).
 */
_kernel_oserror *output_string(const char *s, uint8_t min, uint8_t max, PDriverPSGlobalWorkspace *pw);

/* Send the string pointed to by s and containing len characters, but only
 * outputting characters between min and max (inclusive).
 */
_kernel_oserror *output_stringN(const char *s, int32_t len, uint8_t min, uint8_t max,
                                PDriverPSGlobalWorkspace *pw);

/* Put an immediate string through OS_GSTrans and send the results. */
_kernel_oserror *output_immgstring(const char *s, PDriverPSGlobalWorkspace *pw);

/* Put the string pointed to by s through OS_GSTrans and send the results. */
_kernel_oserror *output_gstring(const char *s, PDriverPSGlobalWorkspace *pw);

/* Output a byte as a two digit hexadecimal number. */
_kernel_oserror *output_hexbyte(uint8_t value, PDriverPSGlobalWorkspace *pw);

/* Output an integer in decimal format. */
_kernel_oserror *output_number(int32_t value, PDriverPSGlobalWorkspace *pw);

/* Output an integer in decimal format, followed by a space. */
_kernel_oserror *output_numberspace(int32_t value, PDriverPSGlobalWorkspace *pw);

/* Output a coordinate pair (x, y) in decimal format. */
_kernel_oserror *output_coordpair(int32_t x, int32_t y, PDriverPSGlobalWorkspace *pw);

/* Output the RGB value in the top 24 bits of bbGGRR00 in decimal format. */
_kernel_oserror *output_rgbvalue(uint32_t bbGGRR00, PDriverPSGlobalWorkspace *pw);

/* Read the value of a system variable and print it to the output stream. */
_kernel_oserror *output_variable(const char *name, PDriverPSGlobalWorkspace *pw);

/* Buffered byte output. */
_kernel_oserror *bput(char ch, PDriverPSGlobalWorkspace *pw);
_kernel_oserror *bput_flush(PDriverPSGlobalWorkspace *pw);

/* Arithmetic helpers used by PageBox. */
void arith_dpmult(int32_t a, int32_t b, int32_t *lo, int32_t *hi);
void arith_dpdivmod(int32_t dividend_lo, int32_t dividend_hi, uint32_t divisor,
                    int32_t *quotient, uint32_t *remainder);

#if Medusa
/* Massage a sprite mode word into an 8bpp greyscale mode of same DPI. */
uint32_t medusa_same_dpi_g256_mode(uint32_t mode_word);
#endif

/* PostScript Level 2 ASCII85 encoding. */
_kernel_oserror *ascii85_begin(PDriverPSGlobalWorkspace *pw);
_kernel_oserror *ascii85_block(const uint8_t *data, uint32_t length, PDriverPSGlobalWorkspace *pw);
_kernel_oserror *ascii85_byte(uint8_t value, PDriverPSGlobalWorkspace *pw);
_kernel_oserror *ascii85_end(PDriverPSGlobalWorkspace *pw);

#endif
