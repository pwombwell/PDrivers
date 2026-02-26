#ifndef PDRIVERPDF_FONT_H
#define PDRIVERPDF_FONT_H

#include <stdint.h>

#include "Core/Device.h"

/* Font handling entry points are declared in Core/Device.h. */

/* Helpers used by PageBox and font mapping. */
int font_locateescape(const char **text_in_out, char letter);
int font_locatename(const char **name_in_out);
int font_compareR4andR5(const char *lhs, const char *rhs);
int font_comparenames(const char *a, const char *b);

#endif
