#include "kernel.h"

#include "RLib.h"
#include "OS.h"

#include "swis.h"

Error* OS::xreadVduVariables(VDUVarList const* varList, int* valueList)
{
    return _swix(OS_ReadVduVariables, _INR(0,1), uint32_t(varList), uint32_t(valueList));
}
