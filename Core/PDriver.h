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
#define ASSERT_RISCOS_BYTES(Type, Size) static_assert(sizeof(Type) == (Size))
#define ASSERT_RISCOS_WORDS(Type, Size) static_assert(sizeof(Type) == (Size * 4))
#else
#define ASSERT_RISCOS_BYTES(Type, Size)
#define ASSERT_RISCOS_WORDS(Type, Size)
#endif

// Capture sits on the Device.h API boundary - sometimes we need to capture more.
#if CaptureTrace
MyError capturetrace_log(const CoreJobWS& job, const char* format, ...);
#endif

// Flags for PDriver_DeclareFont and font_declare() (ie. both APIs).
enum DeclareFont_Flag {
    DeclareFont_Flag_None        = 0,
    DeclareFont_Flag_NoDownload  = 1u<<0, // set => don't download font if not present on device
    DeclareFont_Flag_Kern        = 1u<<1  // kerning is applied
};

#endif
