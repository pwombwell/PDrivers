#ifndef CORE_PDRIVER_H
#define CORE_PDRIVER_H

#include "Config.h"
#include "ErrorBlocks.h"

#include "RLib/RLib.h"
#include "RLib/Geometry.h"
#include "RLib/OS.h"
#include "RLib/Draw.h"
#include "RLibX/OS.h"

class CoreJobWS;
class PDriverInfo;
struct PDriverPageSize;
struct SetPDriverInfo;

using namespace riscos::Geometry;

// Check the size of a struct when compiling for RISC OS Classic.
#ifdef __NORCROFT
#define RISCOS_SIZE_ASSERT(Type, Size) static_assert(sizeof(Type) == (Size))
#else
#define RISCOS_SIZE_ASSERT(Type, Size)
#endif

// Flags for PDriver_DeclareFont and font_declare() (ie. both APIs).
enum DeclareFont_Flag {
    None        = 0,
    NoDownload  = 1u<<0, // set => don't download font if not present on device
    Kern        = 1u<<1  // kerning is applied
};

#endif
