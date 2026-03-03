#ifndef CORE_ERROR_H
#define CORE_ERROR_H

#include "kernel.h"

/* Error handling routines. */

class CoreGlobalWorkspace;

/* Make an error persistent, normally adding a suffix. */
_kernel_oserror *makepersistenterror(CoreGlobalWorkspace *core_ws,
                                    _kernel_oserror *err);

/* Make an error persistent without adding a suffix. */
_kernel_oserror *makepersistentnosuffix(CoreGlobalWorkspace *core_ws,
                                       _kernel_oserror *err);

/* Return the pending persistent error (if any). */
_kernel_oserror *checkpersistenterror(CoreGlobalWorkspace *core_ws);

/* Enable escape handling and passthrough of OS_WriteC. */
_kernel_oserror *enableescapes(CoreGlobalWorkspace *core_ws);

/* Disable escapes and report any pending escape condition. */
_kernel_oserror *disableandcheckescapes(CoreGlobalWorkspace *core_ws);

#endif
