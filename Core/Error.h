#ifndef CORE_ERROR_H
#define CORE_ERROR_H

/* Error handling routines. */

class CoreWS;

/* Make an error persistent, normally adding a suffix. */
_kernel_oserror *makepersistenterror(CoreWS *core_ws,
                                    _kernel_oserror *err);

/* Make an error persistent without adding a suffix. */
_kernel_oserror *makepersistentnosuffix(CoreWS *core_ws,
                                       _kernel_oserror *err);

/* Return the pending persistent error (if any). */
_kernel_oserror *checkpersistenterror(CoreWS *core_ws);

/* Enable escape handling and passthrough of OS_WriteC. */
_kernel_oserror *enableescapes(CoreWS *core_ws);

/* Disable escapes and report any pending escape condition. */
_kernel_oserror *disableandcheckescapes(CoreWS *core_ws);

#endif
