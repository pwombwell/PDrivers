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

namespace riscos { namespace Utils { class String; } }

using namespace riscos::Geometry;
using String = riscos::Utils::String;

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
