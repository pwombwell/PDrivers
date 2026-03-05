#include "Core/PDriver.h"
#include "Sprite.h"

#if Medusa
/* Massage a sprite mode word (in R6) into a similar DPI mode word but which
 * is 8bpp for greyscaling purposes.
 */
Sprite::ModeWord medusa_same_dpi_g256_mode(Sprite::ModeWord modeWord)
{
    return Sprite::ModeWord3(Sprite::Type_Bpp8,
                             modeWord.dpiH(), modeWord.dpiV());
}
#endif
