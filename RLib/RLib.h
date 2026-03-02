#pragma once

typedef _kernel_oserror Error;

#if defined(__CC_NORCROFT)
#define nullptr 0
#ifndef INT64_MAX
typedef long long int64_t;
typedef unsigned long long uint64_t;
#endif
#endif // CC_NORCROFT

class RLib {
public:
    template<typename T>
    static T& min(T& x, T&y) { return x < y ? x : y; }

}; // namespace RLib