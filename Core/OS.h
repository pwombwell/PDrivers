#ifndef CORE_OS_H
#define CORE_OS_H

#include "RLib/MessageTrans.h"
#include "RLibX/Utils/Debug.h"

#include "RLibX/ColourTrans.h"
#include "RLib/Draw.h"
#include "RLib/Font.h"
#include "RLibX/JPEG.h"
#include "RLibX/MakePSFont.h"
#include "RLib/OS.h"
#include "RLibX/Sprite.h"

typedef void* EnvironmentHandler[3];

// Note no constructors are called with rma_claim*().
MyError rma_claim(size_t size, void*& block);
MyError rma_free(const void* block);

// All deprecated. Use namespaced varants in RLib.
MyError OS_CallPaletteV(uint32_t logical, uint32_t type,
                                 uint32_t &firstFlash, uint32_t &secondFlash,
                                 bool &complete);

MyError XOS_ModuleRMADesc(uint32_t& largestFree, uint32_t& totalFree);
MyError XOS_ReadEscapeState(int *escaped);
MyError XOS_ReadPalette(uint32_t logical, uint32_t type, 
                                 uint32_t &firstFlash, uint32_t &secondFlash);

MyError XOS_ReadMemMapInfo(uint32_t& pageSize);
MyError XOS_ReadUnsigned(uint32_t base, const char *text, uint32_t& value);
MyError XWimp_ClaimFreeMemory(uint32_t reason,
                                      uint32_t& bytes_in_out,
                                      uint32_t& slot_out);

MyError XOS_Byte(uint32_t *r0, uint32_t *r1, uint32_t *r2);


MyError XOS_WriteI(uint32_t value);
MyError XOS_ReadDynamicArea(int32_t area, void **address_out);
MyError XOS_ChangeDynamicArea(int32_t area, int32_t change);
MyError XOS_CLI(const char *command);
MyError XOS_UpCall(uint32_t r0, uint32_t r1, void *r2);
MyError XOS_WriteC(uint32_t value);
MyError XOS_WriteN(const void *buffer, uint32_t len);
MyError XOS_SetColour(uint32_t flags, uint32_t colour);

MyError XFont_CurrentFont(FontHandle &font, uint32_t &bg, uint32_t &fg, uint32_t &offset);

MyError XOS_SpriteInitArea(Sprite::Area* area); // SpriteOp 9 + 256

MyError XJPEG_PlotScaled(const void *jpeg, int32_t x, int32_t y,
                                 const int32_t *scale, uint32_t length,
                                 uint32_t flags);
MyError XJPEG_PDriverIntercept(uint32_t on);
MyError XOS_Word(uint32_t reason, void *block);

#endif
