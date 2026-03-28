#ifndef CORE_WRCH_H
#define CORE_WRCH_H

#include <stdint.h>

class CoreWS;

/* The WrchV interception routine. */
MyError interceptwrch(CoreWS& ws, uint8_t ch);

/* Deal with a VDU 26 sequence (set default box and cursors). */
MyError wrch_defaultbox(CoreWS& ws);

/* Deal with OS_SpriteOp reason code &18 (select sprite for VDU code). */
MyError wrch_selectsprite(CoreWS& ws,
                                  const void *sprite_area,
                                  const void *sprite_name);

#endif
