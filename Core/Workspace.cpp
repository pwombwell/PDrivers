#include "Workspace.h"
#include <string.h>

CoreWS&
CoreWS::instance() {
    return PDriverWS::instance();
}
