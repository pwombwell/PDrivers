#ifndef CORE_ERROR_H
#define CORE_ERROR_H

/* Error handling routines. */

class CoreWS;

/* Make an error persistent, normally adding a suffix. */
MyError makepersistenterror(CoreWS& ws,
                                    MyError err);

/* Make an error persistent without adding a suffix. */
MyError makepersistentnosuffix(CoreWS& ws,
                                       MyError err);

/* Return the pending persistent error (if any). */
MyError checkpersistenterror(CoreWS& ws);

/* Enable escape handling and passthrough of OS_WriteC. */
MyError enableescapes(CoreWS& ws);

/* Disable escapes and report any pending escape condition. */
MyError disableandcheckescapes(CoreWS& ws);

#endif
