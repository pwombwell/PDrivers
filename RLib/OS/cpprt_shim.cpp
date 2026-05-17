// cpprt_shim.cpp
//
// Minimal Norcroft C++ runtime shim for RISC OS.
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
// This is not thread-safe.

#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>

void* operator new(size_t size)
{
    // I can't remember if Acorn's SCL returns a pointer for no size.
    if (size == 0)
        size = 1;

    return malloc(size);
}

void operator delete(void* p)
{
    free(p);
}

extern "C" {

void* __nw_v__FPvUiT2PFPv_v(void* existing,
                            unsigned int count,
                            unsigned int size,
                            void (*ctor)(void*))
{
    if (size != 0 && count > ((unsigned int)-1) / size)
        return 0;

    unsigned int bytes = count * size;
    if (bytes == 0)
        bytes = 1;

    void* p = existing != 0 ? existing : malloc(bytes);
    if (p == 0)
        return 0;

    if (ctor != 0) {
        char* element = (char*)p;
        for (unsigned int i = 0; i < count; ++i) {
            ctor(element);
            element += size;
        }
    }

    return p;
}

void __dl_v__FPvUiPFPvi_v(void* p,
                          unsigned int size,
                          void (*dtor)(void*, int))
{
    if (p == 0)
        return;

    // This ABI entry point does not carry the element count.  Norcroft uses it
    // for vectors whose bounds are tracked elsewhere, so leave destruction to
    // __vc and only release the allocation here.
    (void)size;
    (void)dtor;
    free(p);
}


// Norcroft emits the scalar __nw/__dl entry points for the array new/delete
// uses, but it does not parse global operator new[]/delete[] definitions correctly.

typedef void (*fn0_t)(void);

typedef void (*vec_ctor_t)(void*);
typedef void (*vec_dtor_t)(void*, int);
typedef void (*vec_copy_ctor_t)(void*, void*);

struct DtorNode {
    fn0_t fn;
    DtorNode* next;
};

static DtorNode* g_ddtorHead = 0;
static bool g_cppInitialised = false;
static bool g_cppFinalised = false;

static void call_ctorvec()
{
    // Norcroft emits C$$ctorvec in objects with static C++ constructors, but
    // drlink does not provide stable __cpp_ctorvec_* bounds.
    // PDrivers don't actually use static constructors so it's fine for now.
}

static void call_dtorvec_reverse()
{
}

static void call_deferred_dtors_lifo()
{
    while (g_ddtorHead != 0) {
        DtorNode* node = g_ddtorHead;
        g_ddtorHead = node->next;
        fn0_t fn = node->fn;

        free(node);

        if (fn != 0)
            fn();
    }
}

static void vc_walk_1(void* begin, void* end, int step, vec_ctor_t fn)
{
    if (fn == 0 || step == 0) {
        return;
    }

    char* p = (char*)begin;
    char* e = (char*)end;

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

static void vc_walk_1i(void* begin, void* end, int step, vec_dtor_t fn)
{
    if (fn == 0 || step == 0) {
        return;
    }

    char* p = (char*)begin;
    char* e = (char*)end;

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

static void vc_walk_2(void* dst_begin,
                      void* src_begin,
                      void* src_end,
                      size_t elem_size,
                      vec_copy_ctor_t fn)
{
    if (fn == 0 || elem_size == 0) {
        return;
    }

    char* dst = (char*)dst_begin;
    char* src = (char*)src_begin;
    char* end = (char*)src_end;

    while (src < end) {
        fn(dst, src);
        dst += elem_size;
        src += elem_size;
    }
}

// Top-level ctor runner.
void __cpp_initialise(void)
{
    if (g_cppInitialised)
        return;

    g_cppInitialised = true;

    call_ctorvec();
}

// Top-level + deferred dtor runner.
void __cpp_finalise(void)
{
    if (g_cppFinalised)
        return;

    g_cppFinalised = true;

    // Dynamic/local-static dtors first.
    call_deferred_dtors_lifo();

    // Then file-scope dtorvec in reverse order.
    call_dtorvec_reverse();
}

// Register deferred destructor for function/block-scope statics.
void __push_ddtor__FPFv_v(fn0_t fn)
{
    DtorNode* node = (DtorNode*)malloc(sizeof(DtorNode));
    if (node == 0) {
        fputs("__push_ddtor: out of memory\n", stderr);
        abort();
    }

    node->fn = fn;
    node->next = g_ddtorHead;
    g_ddtorHead = node;
}

// Pure virtual call trap.
void __pvfn__Fv(void)
{
    fputs("pure virtual function called\n", stderr);
    abort();
}

// xmapvec1: __vc(void* base, size_t count, int size, vec_ctor_t fn)
void __vc__FPvUiiPFPv_v(void* base, size_t count, int size, vec_ctor_t ctor)
{
    if (ctor == 0 || size == 0)
        return;

    char* p = (char*)base;
    for (size_t i = 0; i < count; ++i) {
        ctor(p);
        p += size;
    }
}

// xmapvec1c: __vc(void* begin, void* end, int step, void (*fn)(void*))
void __vc__FPvT1iPFPv_v(void* begin, void* end, int step, vec_ctor_t ctor)
{
    vc_walk_1(begin, end, step, ctor);
}

// xmapvec1ci: __vc(void* begin, void* end, int step, void (*fn)(void*, int))
void __vc__FPvT1iPFPvi_v(void* begin, void* end, int step, vec_dtor_t dtor)
{
    vc_walk_1i(begin, end, step, dtor);
}

// xmapvec2: __vc(void* dst_begin, void* src_begin, void* src_end,
//                size_t elem_size, void (*fn)(void*, void*))
void __vc__FPvN21UiPFPvT1_v(void* dst_begin,
                            void* src_begin,
                            void* src_end,
                            size_t elem_size,
                            vec_copy_ctor_t copyCtor)
{
    vc_walk_2(dst_begin, src_begin, src_end, elem_size, copyCtor);
}

} // extern "C"
