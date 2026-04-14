// cpprt_shim.cpp
//
// Minimal Norcroft C++ runtime shim for older RISC OS environments.
//
// Covers:
//   __cpp_initialise
//   __cpp_finalise
//   __push_ddtor__FPFv_v
//   __pvfn__Fv
//   __vc__FPvT1iPFPv_v
//   __vc__FPvT1iPFPvi_v
//   __vc__FPvN21UiPFPvT1_v
//
// Assumptions:
// - linker provides ctor/dtor vector bounds
// - top-level dtors should run after deferred/local-static dtors
// - local-static dtors are registered dynamically via __push_ddtor
// - vector dtor callback should be invoked with delete-flag 0
//
// This is intentionally simple and not thread-safe.

#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>

void* operator new(size_t size)
{
    if (size == 0u) {
        size = 1u;
    }
    return malloc(size);
}

void operator delete(void* p)
{
    free(p);
}

void* operator new[](size_t size)
{
    if (size == 0u) {
        size = 1u;
    }
    return malloc(size);
}

void operator delete[](void* p)
{
    free(p);
}

extern "C" {

// These names are easiest to access through small aliases.
// See the assembler stub below.
extern void (*__cpp_ctorvec_base[])(void);
extern void (*__cpp_ctorvec_limit[])(void);
extern void (*__cpp_dtorvec_base[])(void);
extern void (*__cpp_dtorvec_limit[])(void);

} // extern "C"

namespace {

typedef void (*fn0_t)(void);
typedef void (*vec1_t)(void *);
typedef void (*vec1i_t)(void *, int);
typedef void (*vec2_t)(void *, void *);

struct DtorNode {
    fn0_t fn;
    DtorNode *next;
};

static DtorNode *g_ddtor_head = 0;
static int g_cpp_initialised = 0;
static int g_cpp_finalised = 0;

static void call_ctorvec()
{
    for (fn0_t *p = __cpp_ctorvec_base; p < __cpp_ctorvec_limit; ++p) {
        if (*p != 0) {
            (*p)();
        }
    }
}

static void call_dtorvec_reverse()
{
    fn0_t *p = __cpp_dtorvec_limit;
    while (p > __cpp_dtorvec_base) {
        --p;
        if (*p != 0) {
            (*p)();
        }
    }
}

static void call_deferred_dtors_lifo()
{
    while (g_ddtor_head != 0) {
        DtorNode *node = g_ddtor_head;
        g_ddtor_head = node->next;
        fn0_t fn = node->fn;
        free(node);
        if (fn != 0) {
            fn();
        }
    }
}

static void vc_walk_1(void *begin, void *end, int step, vec1_t fn)
{
    if (fn == 0 || step == 0) {
        return;
    }

    char *p = static_cast<char *>(begin);
    char *e = static_cast<char *>(end);

    if (step > 0) {
        while (p < e) {
            fn(p);
            p += step;
        }
    } else {
        while (p > e) {
            fn(p);
            p += step;
        }
    }
}

static void vc_walk_1i(void *begin, void *end, int step, vec1i_t fn)
{
    if (fn == 0 || step == 0) {
        return;
    }

    char *p = static_cast<char *>(begin);
    char *e = static_cast<char *>(end);

    if (step > 0) {
        while (p < e) {
            fn(p, 0);
            p += step;
        }
    } else {
        while (p > e) {
            fn(p, 0);
            p += step;
        }
    }
}

static void vc_walk_2(void *dst_begin,
                      void *src_begin,
                      void *src_end,
                      size_t elem_size,
                      vec2_t fn)
{
    if (fn == 0 || elem_size == 0u) {
        return;
    }

    char *dst = static_cast<char *>(dst_begin);
    char *src = static_cast<char *>(src_begin);
    char *end = static_cast<char *>(src_end);

    while (src < end) {
        fn(dst, src);
        dst += elem_size;
        src += elem_size;
    }
}

} // namespace

extern "C" {

// Top-level ctor runner.
void __cpp_initialise(void)
{
    if (g_cpp_initialised) {
        return;
    }
    g_cpp_initialised = 1;
    call_ctorvec();
}

// Top-level + deferred dtor runner.
void __cpp_finalise(void)
{
    if (g_cpp_finalised) {
        return;
    }
    g_cpp_finalised = 1;

    // Dynamic/local-static dtors first.
    call_deferred_dtors_lifo();

    // Then file-scope dtorvec in reverse order.
    call_dtorvec_reverse();
}

// Register deferred destructor for function/block-scope statics.
void __push_ddtor__FPFv_v(fn0_t fn)
{
    DtorNode *node = static_cast<DtorNode *>(malloc(sizeof(DtorNode)));
    if (node == 0) {
        // Brutal but honest. For a runtime shim this is probably better than
        // silently losing the destructor.
        fputs("__push_ddtor: out of memory\n", stderr);
        abort();
    }

    node->fn = fn;
    node->next = g_ddtor_head;
    g_ddtor_head = node;
}

// Pure virtual call trap.
void __pvfn__Fv(void)
{
    fputs("pure virtual function called\n", stderr);
    abort();
}

// __vc(void* begin, void* end, int step, void (*fn)(void*))
void __vc__FPvT1iPFPv_v(void *begin, void *end, int step, vec1_t fn)
{
    vc_walk_1(begin, end, step, fn);
}

// __vc(void* begin, void* end, int step, void (*fn)(void*, int))
void __vc__FPvT1iPFPvi_v(void *begin, void *end, int step, vec1i_t fn)
{
    vc_walk_1i(begin, end, step, fn);
}

// __vc(void* dst_begin, void* src_begin, void* src_end,
//      size_t elem_size, void (*fn)(void*, void*))
void __vc__FPvN21UiPFPvT1_v(void *dst_begin,
                            void *src_begin,
                            void *src_end,
                            size_t elem_size,
                            vec2_t fn)
{
    vc_walk_2(dst_begin, src_begin, src_end, elem_size, fn);
}


} // extern "C"

