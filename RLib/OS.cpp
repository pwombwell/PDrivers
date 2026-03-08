#include "OS.h"

#include "swis.h"

Error* OS::xreadVarValSize(char const* var, int context, VarType varType,
                           int& used, int& contextOut, VarType& varTypeOut)
{
    return _swix(OS_ReadVarVal, _INR(0,4) | _OUTR(2,4),
                 var, 0, -1, context, varType,
                 &used, &contextOut, &varTypeOut);
}

Error* OS::xreadVarVal(char const* var, char* value, int size, int context,
                       VarType varType, int& used, int& contextOut,
                       VarType& varTypeOut)
{
    return _swix(OS_ReadVarVal, _INR(0,4) | _OUTR(2,4),
                 var, value, size, context, varType,
                 &used, &contextOut, &varTypeOut);
}

Error* OS::xsetVarVal(char const* var, void const* value, int size, int context,
                      VarType varType, int& contextOut, VarType& varTypeOut)
{
    return _swix(OS_SetVarVal, _INR(0,4) | _OUTR(3,4),
                 var, value, size, context, varType,
                 &contextOut, &varTypeOut);
}

Error* OS::xreadVduVariables(VDUVarList const* varList, int* valueList)
{
    return _swix(OS_ReadVduVariables, _INR(0,1), varList, valueList);
}

Error* OS::xreadModeVariable(Mode mode, ModeVar var, uint32_t& varVal)
{
    return _swix(OS_ReadModeVariable, _INR(0,1) | _OUT(2),
                 mode.toNumber(), var,
                 &varVal);
}

Error* OS::xreadModeVariable(Mode mode, ModeVar var, uint32_t& varVal, uint32_t& psrOut)
{
    return _swix(OS_ReadModeVariable, _INR(0,1) | _OUT(2) | _OUT(_FLAGS),
                 mode.toNumber(), var,
                 &varVal, &psrOut);
}

Error* OS::xreadDynamicArea(DynamicAreaNo area, void*& areaStart,
                            int& size, int& sizeLimit)
{
    return _swix(OS_ReadDynamicArea, _IN(0) | _OUTR(0,2),
                 area, &areaStart, &size, &sizeLimit);
}
