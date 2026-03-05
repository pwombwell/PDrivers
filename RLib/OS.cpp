#include "RLib.h"
#include "OS.h"

Error *OS::xreadVduVariables(VDUVarList const* varList, int* valueList)
{
    return _swix(OS_ReadVduVariables, _INR(0,1), uint32_t(vars), uint32_t(values));
}
