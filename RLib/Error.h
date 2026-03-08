#ifndef RLIB_ERROR_H
#define RLIB_ERROR_H

#include "RLib.h"

// An unknown sized error block, with null-terminated error message (or tag)
// appended immediately after the block.
struct ErrorView {
    uint32_t errnum;

    const char* message() const { return (const char*)this + sizeof(uint32_t); }
    const char* tag() const { return message(); }

    static const ErrorView* from(const Error* err) { return (const ErrorView*)err; }
    static const ErrorView& from(const Error& err) { return (const ErrorView&)err; }

    // Explicit cast to both `const Error*` and `const _kernel_oserror*` since
    // they are different sizes. If used correctly, it's perfectly safe - bytes
    // after the terminator must not be accessed.
    const Error* toError() const { return (const Error*)this; }
};

// Used by the macro below, to create a minimally-sized error block.
// It can be passed to any method that takes a `const ErrorView&`.
template<size_t N>
struct ErrorBlock { 
    uint32_t errnum;
    char     tag[N];

    // implicit and explicit convertors.
    operator const ErrorView&() const { return (const ErrorView&)*this; }
    const ErrorView& view() const { return (const ErrorView&)*this; }
};

// Insert an inline static error block with tag, matching the behaviour
// of RISC OS macro (in ObjAsm) MakeInternatErrorBlock.
//
// Creates ErrorBlock_##Name, which is an ErrorView.
#define MAKE_INTERNAT_ERROR_BLOCK(Name,Tag) \
    static const ErrorBlock<sizeof(Tag)> ErrorBlock_Tag_##Name = \
        { ErrorNumber_##Name, Tag }; \
    const ErrorView& ErrorBlock_##Name = ErrorBlock_Tag_##Name

#define DECLARE_INTERNAT_ERROR_BLOCK(Name) \
    extern const ErrorView& ErrorBlock_##Name

#endif
