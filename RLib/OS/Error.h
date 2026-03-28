#ifndef RLIB_OS_ERROR_H
#define RLIB_OS_ERROR_H

#include <stddef.h>
#include <stdint.h>

// Detect inclusion of <kernel.h>.
#ifdef __kernel_h
#define RO_KERNEL_INCLUDED
#endif

// OSLib lets us forward-declare os_error, but the optional namespace
// means it isn't as reliable as you'd like.
#ifdef NAMESPACE_OSLIB
namespace OSLib { struct os_error; }
#define OSLIB_ERROR OSLib::os_error
#else
struct os_error;
#define OSLIB_ERROR os_error
#endif

// Detect inclusion of OSLib's os.h.
#ifdef os_H
#define RO_OSLIB_INCLUDED
#endif

namespace riscos {
namespace OS {

// An unknown sized error block, with null-terminated error message (or tag)
// appended immediately after the block.
struct ErrorView {
    uint32_t errnum;
    char     errmess[1];

    const char* message() const { return &errmess[0]; }
    const char* tag() const { return &errmess[0]; }
};

// A RISC OS error block, usually created by the helpers below.
// 
// It can be passed to any method that takes a `const ErrorView&`.
template<size_t N>
struct ErrorBlock {
    uint32_t errnum;
    char     errmess[N];

    static_assert(N <= 252, "Error block string too long.");

    // implicit and explicit convertors.
    operator const ErrorView&() const { return (const ErrorView&)*this; }
    const ErrorView& view() const { return (const ErrorView&)*this; }
};

// An ErrorBlock that's the maximum size RISC OS supports.
typedef ErrorBlock<252> MaxErrorBlock;

// Insert an inline static error block with tag, matching the behaviour
// of RISC OS macro (in ObjAsm) MakeInternatErrorBlock.
//
// Creates ErrorBlock_##Name as the real storage object.
#define MAKE_INTERNAT_ERROR_BLOCK(Name,Tag) \
    const OS::ErrorBlock<sizeof(Tag)> ErrorBlock_##Name = \
        { ErrorNumber_##Name, Tag }

#define DECLARE_INTERNAT_ERROR_BLOCK(Name,Tag) \
    extern const OS::ErrorBlock<sizeof(Tag)> ErrorBlock_##Name

} } // namespace RLib::OS

#endif
