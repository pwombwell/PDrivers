#include "PDriver.h"
#include "Workspace.h"

#include <string.h>

CoreWS& CoreWS::instance()
{
    return PDriverWS::instance();
}

PDriverWS& CoreWS::toPDriverWS()
{
    return (PDriverWS&)*this;
}

const PDriverWS& CoreWS::toPDriverWS() const
{
    return (const PDriverWS&)*this;
}
