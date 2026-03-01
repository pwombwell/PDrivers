//  Minimal C++98 <new> for Norcroft C++.

#ifndef NORCROFT_NEW_H
#define NORCROFT_NEW_H

#include <stddef.h>   // for size_t

// Placement new.
inline void* operator new(size_t, void* p) { return p; }

#endif /* NORCROFT_NEW_H */
