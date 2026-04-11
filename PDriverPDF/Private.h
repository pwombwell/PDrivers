#ifndef PDRIVERPDF_PRIVATE_H
#define PDRIVERPDF_PRIVATE_H

class PDriverWS;
class JobWS;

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
MyError output_PSstring(const uint8_t *str, uint32_t len,
                                 PDriverWS& ws);
MyError output_PSstringBackwards(const uint8_t *str, uint32_t len,
                                          PDriverWS& ws);

/* Ensure that we are using the OS co-ordinate system. */
MyError ensure_OScoords(JobWS& jobWS,
                                 PDriverWS& ws);

/* Ensure that we are using the text co-ordinate system with the correct
 * current font factors.
 */
MyError ensure_textcoords(JobWS& jobWS,
                                   PDriverWS& ws);

/* Output save/restore and update the colour control information accordingly. */
MyError output_save(JobWS& jobWS,
                             PDriverWS& ws);
MyError output_gsave(JobWS& jobWS,
                              PDriverWS& ws);
MyError output_restore(JobWS& jobWS,
                                PDriverWS& ws);
MyError output_grestore(JobWS& jobWS,
                                 PDriverWS& ws);

/* Send the single character to the file handle. */
MyError output_character(uint8_t ch, PDriverWS& ws);

/* Send an immediate string (terminated by ASCII 0). */
MyError output_immstring(const char *s, PDriverWS& ws);

/* Send the string pointed to by s and terminated by any character not
 * between min and max (inclusive).
 */
MyError output_string(const char *s, uint8_t min, uint8_t max,
                               PDriverWS& ws);

/* Send the string pointed to by s and containing len characters, but only
 * outputting characters between min and max (inclusive).
 */
MyError output_stringN(const char *s, int32_t len, uint8_t min, uint8_t max,
                                PDriverWS& ws);

/* Put an immediate string through OS_GSTrans and send the results. */
MyError output_immgstring(const char *s, PDriverWS& ws);

/* Put the string pointed to by s through OS_GSTrans and send the results. */
MyError output_gstring(const char *s, PDriverWS& ws);

/* Output a byte as a two digit hexadecimal number. */
MyError output_hexbyte(uint8_t value, PDriverWS& ws);

/* Output an integer in decimal format. */
MyError output_number(int32_t value, PDriverWS& ws);

/* Output an integer in decimal format, followed by a space. */
MyError output_numberspace(int32_t value, PDriverWS& ws);

/* Output an OS::Unit (int) in decimal format, followed by a space. */
MyError output_numberspace(OS::Unit value, PDriverWS& ws);

/* Output a fixed-point value as a decimal real (numerator/denominator). */
MyError output_real(int32_t numerator,
                             int32_t denominator,
                             PDriverWS& ws);

/* Output a byte buffer verbatim (binary-safe). */
MyError output_bytes(const uint8_t *data,
                              uint32_t length,
                              PDriverWS& ws);

/* Output a coordinate pair (x, y) in decimal format. */
MyError output_coordpair(int32_t x, int32_t y, PDriverWS& ws);

/* Output the RGB value in the top 24 bits of bbGGRR00 in decimal format. */
MyError output_rgbvalue(uint32_t bbGGRR00, PDriverWS& ws);

/* Read the value of a system variable and print it to the output stream. */
MyError output_variable(const char *name, PDriverWS& ws);

/* Buffered byte output. */
MyError bput(char ch, JobWS& jobWS);
MyError bput_flush(JobWS& jobWS);
MyError bput(char ch, PDriverWS& ws);
MyError bput_flush(PDriverWS& ws);

/* ---- PDF writer helpers ---- */
MyError pdf_begin_document(JobWS& jobWS,
                                    PDriverWS& pdf_ws,
                                    const char *title);
MyError pdf_end_document(JobWS& jobWS,
                                  PDriverWS& pdf_ws);
MyError pdf_begin_page(int32_t left,
                                int32_t bottom,
                                int32_t right,
                                int32_t top,
                                JobWS& jobWS,
                                PDriverWS& pdf_ws);
MyError pdf_end_page(JobWS& jobWS,
                              PDriverWS& pdf_ws);

/* Arithmetic helpers used by PageBox. */
void arith_dpmult(int32_t a, int32_t b, int32_t *lo, int32_t *hi);
void arith_dpdivmod(int32_t dividend_lo, int32_t dividend_hi, uint32_t divisor,
                    int32_t *quotient, uint32_t *remainder);

#endif
