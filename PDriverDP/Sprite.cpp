#include "Core/PDriver.h"

#include "JobWS.h"

#include "Common/ColTrans.h"

#include "Core/Workspace.h"

void sprite_clear32Ktable(JobWS& jobWS)
{
    jobWS.colourTrans32K.init();
    jobWS.colourTrans32K_4 = 0;
}

void sprite_free32Ktable(JobWS& jobWS)
{
    (void)jobWS.colourTrans32K.free();
    jobWS.colourTrans32K_4 = 0;
}
