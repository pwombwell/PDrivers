#include "Core/PDriver.h"
#include "ScreenDump.h"

#include "Core/Workspace.h"

MyError screendump_dump(int32_t handle)
{
    (void)handle;
    return CoreWS::instance().messages.lookupError(ErrorBlock_PrintNoScreenDump, "PDriverPDF");
}
